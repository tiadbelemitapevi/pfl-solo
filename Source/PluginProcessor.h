#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PflCore.h"

// Um só plugin com duas funções:
//  - Canal:   vai no ÚLTIMO slot de insert de cada canal. Deixa o áudio passar
//             intacto. LIGADO = canal em PFL; DESLIGADO (bypass) = sem PFL.
//  - Monitor: vai no aux de monitor (MON). Sem nenhum canal em PFL, deixa passar
//             o que chega no aux; com PFL, toca só os canais em PFL.
class PflAudioProcessor final : public juce::AudioProcessor,
                                private juce::Timer
{
public:
    enum Mode { modeChannel = 0, modeMonitor = 1 };

    PflAudioProcessor();
    ~PflAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    // Em bypass o Logic não chama processBlock (ou chama processBlockBypassed,
    // que não copia nada): é isso que tira o canal do PFL.

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }

    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void updateTrackProperties (const TrackProperties& properties) override;

    //==============================================================================
    // Usado pela interface (thread de mensagens).
    int  getActiveMode() const noexcept                 { return activeMode.load(); }
    int  getSlot() const noexcept                       { return slotIndex.load(); }
    bool isLive() const noexcept;           // Canal: plugin ligado (em PFL) agora
    float getLevel() const noexcept;
    int  getNumAudible() const noexcept                 { return mixer.numAudible(); }

    static int64_t wallClockNs() noexcept;

    juce::String getCustomName() const;
    void setCustomName (const juce::String& name);
    juce::String getTrackName() const;
    juce::String getDisplayName() const;

    // 0 = sem relógio do Logic, 1 = host time, 2 = sample time
    int  getClockKind() const noexcept                  { return hostClockOk.load(); }

    // Monitor: quando o Logic chamou o processamento pela última vez e o nível
    // que está chegando no aux (o programa, normalmente a LIVE).
    int64_t getMonitorLastProcessNs() const noexcept    { return monitorLastProcessNs.load(); }
    int64_t getMonitorLastSignalNs() const noexcept     { return monitorLastSignalNs.load(); }
    const pfl::MonitorMixer& getMixer() const noexcept  { return mixer; }
    double getCurrentSampleRate() const noexcept        { return currentSampleRate.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void applyMode (int wanted);

    pfl::Registry& reg;
    pfl::MonitorMixer mixer;

    std::atomic<int>    activeMode { -1 };
    std::atomic<int>    slotIndex  { -1 };
    std::atomic<int>    hostClockOk { 0 };
    std::atomic<int64_t> monitorLastProcessNs { 0 };
    std::atomic<int64_t> monitorLastSignalNs { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    int64_t lastProcessWallNs = 0;          // só a thread de áudio
    int64_t lastProcessHostNs = 0;          // só a thread de áudio
    double  lastRenderSampleTime = -1.0;    // só a thread de áudio
    int     lastRenderN = 0;                // só a thread de áudio

    std::atomic<float>* modeParam      = nullptr;
    std::atomic<float>* pflLevelParam  = nullptr;
    std::atomic<float>* programParam   = nullptr;

    juce::SpinLock nameLock;
    juce::String trackName;     // vem do Logic (nome do canal)
    juce::String customName;    // digitado pelo usuário (tem prioridade)
    juce::String lastWrittenName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PflAudioProcessor)
};
