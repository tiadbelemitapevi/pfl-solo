#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <chrono>

// Preenchidos pelo wrapper AU (JUCE com um pequeno patch, ver CI) logo antes de
// cada processBlock, na mesma thread: o carimbo de tempo que o Logic passou.
namespace pflhost
{
    thread_local double       renderSampleTime = 0.0;
    thread_local unsigned int renderTimeFlags  = 0;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PflAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, String::fromUTF8 ("Função"),
                                                        StringArray { "Canal", "Monitor" }, 0,
                                                        AudioParameterChoiceAttributes().withAutomatable (false)));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pflLevel", 1 }, "Volume PFL",
                                                       NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes()
                                                           .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })
                                                           .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "program", 1 }, "Programa durante PFL",
                                                       NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -60.0f,
                                                       AudioParameterFloatAttributes()
                                                           .withStringFromValueFunction ([] (float v, int) { return v <= -59.9f ? String ("mudo") : String (v, 1) + " dB"; })
                                                           .withValueFromStringFunction ([] (const String& t) { return t.trim().startsWithIgnoreCase ("m") ? -60.0f : t.getFloatValue(); })));

    return layout;
}

PflAudioProcessor::PflAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PFLSOLO", createLayout()),
      reg (pfl::registry())
{
    modeParam      = apvts.getRawParameterValue ("mode");
    pflLevelParam  = apvts.getRawParameterValue ("pflLevel");
    programParam   = apvts.getRawParameterValue ("program");

    applyMode ((int) modeParam->load());
    startTimerHz (20);
}

PflAudioProcessor::~PflAudioProcessor()
{
    stopTimer();
    applyMode (-1);
}

//==============================================================================
void PflAudioProcessor::applyMode (int wanted)
{
    const int current = activeMode.load();

    if (wanted == current)
        return;

    // Sai do modo atual. A thread de áudio para de usar o slot antes de ele ser liberado.
    activeMode.store (-1);

    if (current == modeChannel)
    {
        const int s = slotIndex.exchange (-1);
        reg.release (s);
        lastWrittenName = {};
    }
    else if (current == modeMonitor)
    {
        reg.monitorCount.fetch_sub (1);
    }

    // Entra no novo modo.
    if (wanted == modeChannel)
    {
        slotIndex.store (reg.claim());
    }
    else if (wanted == modeMonitor)
    {
        reg.monitorCount.fetch_add (1);
    }

    activeMode.store (wanted);
}

void PflAudioProcessor::timerCallback()
{
    const int wanted = juce::jlimit (0, 1, (int) modeParam->load());

    if (wanted != activeMode.load())
        applyMode (wanted);

    if (activeMode.load() == modeChannel)
    {
        const int s = slotIndex.load();

        if (s >= 0)
        {
            const auto name = getDisplayName();

            if (name != lastWrittenName)
            {
                // Copia em UTF-8 sem cortar um caractere no meio.
                juce::String shortName = name;
                while (shortName.isNotEmpty() && (int) shortName.getNumBytesAsUTF8() >= pfl::kMaxNameLen)
                    shortName = shortName.dropLastCharacters (1);

                auto& slot = reg.slots[s];
                std::memset (slot.name, 0, sizeof (slot.name));
                shortName.copyToUTF8 (slot.name, sizeof (slot.name));
                lastWrittenName = name;
            }
        }
    }
}

//==============================================================================
void PflAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    currentSampleRate.store (sampleRate);
    lastRenderSampleTime = -1.0;
    lastRenderN = 0;
    mixer.prepare (sampleRate);
}

bool PflAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void PflAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n     = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());

    if (n <= 0 || numCh <= 0)
        return;

    reg.noteBlockSize (n);

    int64_t hostNs = 0;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto h = pos->getHostTimeNs())
                hostNs = (int64_t) *h;

    const int mode = activeMode.load (std::memory_order_acquire);
    const double sr = currentSampleRate.load (std::memory_order_relaxed);
    const int64_t now = wallClockNs();

    // Relógio do Logic para alinhar os canais: o host time, se vier; senão, o
    // sample time do carimbo do AU, desde que ele ande certinho de bloco em bloco
    // (com o transporte parado ele pode ficar congelado).
    int64_t clockNs = 0;
    int clockKind = 0;
    bool sampleClockValid = false, sampleClockContinuous = false;

    if (hostNs != 0)
    {
        clockNs = hostNs;
        clockKind = 1;
    }
    else if ((pflhost::renderTimeFlags & 1u) != 0)   // kAudioTimeStampSampleTimeValid
    {
        const double st = pflhost::renderSampleTime;
        const bool frozen = lastRenderN > 0 && std::abs (st - lastRenderSampleTime) < 0.5;
        sampleClockValid = ! frozen;   // congelado (transporte parado, em alguns hosts): não serve
        sampleClockContinuous = lastRenderN > 0 && std::abs (st - (lastRenderSampleTime + lastRenderN)) < 2.0;
        lastRenderSampleTime = st;
        lastRenderN = n;

        if (sampleClockContinuous)
        {
            clockNs = (int64_t) std::llround (st * 1.0e9 / (sr > 0 ? sr : 48000.0));
            clockKind = 2;
        }
    }

    hostClockOk.store (clockKind, std::memory_order_relaxed);

    if (mode == modeChannel)
    {
        // O áudio do canal passa intacto; só é copiado para o Monitor.
        // Se o Logic ficou um tempo sem chamar este plugin (estava desligado),
        // começa um trecho novo: o que estava no buffer antes não é tocado.
        // Com o relógio de amostras do Logic: começa trecho novo quando ele salta
        // (plugin religado, locate, volta do ciclo). Sem ele, pelo tempo parado.
        // Na reprodução o Logic processa em rajadas, então o relógio do sistema
        // sozinho não serve para isso.
        const int64_t blockNs = (int64_t) (1.0e9 * n / (sr > 0 ? sr : 48000.0));
        bool newRun;

        if (sampleClockValid)
        {
            newRun = ! sampleClockContinuous;
        }
        else
        {
            const int64_t gap = (hostNs != 0 && lastProcessHostNs != 0) ? hostNs - lastProcessHostNs
                                                                         : now - lastProcessWallNs;
            newRun = lastProcessWallNs == 0 || gap > 3 * blockNs + 2'000'000 || gap < 0;
        }

        lastProcessWallNs = now;
        lastProcessHostNs = hostNs;

        const int s = slotIndex.load (std::memory_order_acquire);

        if (s >= 0)
            pfl::writeTapBlock (reg.slots[s], buffer.getArrayOfReadPointers(), numCh, n,
                                clockNs, clockKind, sr, newRun, now);
    }
    else if (mode == modeMonitor)
    {
        const float pflGain  = juce::Decibels::decibelsToGain (pflLevelParam->load());
        const float progDb   = programParam->load();
        const float progGain = progDb <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (progDb);

        // Nível do que chega no aux (antes do PFL): serve para avisar se a LIVE
        // não está sendo enviada para o aux de monitor.
        float peak = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));
        if (peak > 1.0e-5f)   // acima de -100 dB
            monitorLastSignalNs.store (now, std::memory_order_relaxed);
        monitorLastProcessNs.store (now, std::memory_order_relaxed);

        mixer.process (buffer.getArrayOfWritePointers(), numCh, n, clockNs, clockKind, now, pflGain, progGain);
    }

    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch)
        if (ch >= getTotalNumInputChannels())
            buffer.clear (ch, 0, n);
}

//==============================================================================
int64_t PflAudioProcessor::wallClockNs() noexcept
{
    return (int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool PflAudioProcessor::isLive() const noexcept
{
    const int s = slotIndex.load();
    return s >= 0 && activeMode.load() == modeChannel && pfl::isSlotLive (reg.slots[s], wallClockNs());
}

float PflAudioProcessor::getLevel() const noexcept
{
    const int s = slotIndex.load();
    return s >= 0 ? reg.slots[s].level.load() : 0.0f;
}

juce::String PflAudioProcessor::getCustomName() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    return customName;
}

void PflAudioProcessor::setCustomName (const juce::String& name)
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    customName = name.trim();
}

juce::String PflAudioProcessor::getTrackName() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    return trackName;
}

juce::String PflAudioProcessor::getDisplayName() const
{
    {
        const juce::SpinLock::ScopedLockType sl (nameLock);

        if (customName.isNotEmpty()) return customName;
        if (trackName.isNotEmpty())  return trackName;
    }

    const int s = slotIndex.load();
    return s >= 0 ? "Canal " + juce::String (s + 1) : juce::String ("Canal");
}

void PflAudioProcessor::updateTrackProperties (const TrackProperties& properties)
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    trackName = properties.name.trim();
}

//==============================================================================
void PflAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("customName", getCustomName(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PflAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            setCustomName (state.getProperty ("customName").toString());
            apvts.replaceState (state);
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* PflAudioProcessor::createEditor()
{
    return new PflEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PflAudioProcessor();
}
