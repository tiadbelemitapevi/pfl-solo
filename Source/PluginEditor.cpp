#include "PluginEditor.h"
#include <climits>

using namespace juce;

namespace pflui
{
    float levelToFraction (float linear)
    {
        const float db = Decibels::gainToDecibels (linear, -60.0f);
        return jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    static String u (const char* utf8) { return String::fromUTF8 (utf8); }

    static void styleLabel (Label& l, float size, Colour c, bool bold = false)
    {
        l.setFont (FontOptions (size, bold ? Font::bold : Font::plain));
        l.setColour (Label::textColourId, c);
        l.setJustificationType (Justification::centredLeft);
    }
}

//==============================================================================
ChannelTile::ChannelTile (int slotIndex, uint32_t serialNumber, String channelName)
    : slot (slotIndex), serial (serialNumber), name (std::move (channelName))
{
    refresh (PflAudioProcessor::wallClockNs());
}

void ChannelTile::refresh (int64_t nowNs)
{
    auto& s = pfl::registry().slots[slot];
    const bool same = s.claimed.load() == 1 && s.serial.load() == serial;
    const bool on = same && pfl::isSlotLive (s, nowNs);
    const float lv = on ? pflui::levelToFraction (s.level.load()) : 0.0f;

    if (on != pflOn || std::abs (lv - shownLevel) > 0.01f)
    {
        pflOn = on;
        shownLevel = lv;
        repaint();
    }
}

void ChannelTile::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (pflOn ? pflui::orange : pflui::tileOff);
    g.fillRoundedRectangle (r, 6.0f);

    auto meterArea = r.removeFromBottom (6.0f).reduced (6.0f, 0.0f).translated (0.0f, -4.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (meterArea);
    g.setColour (shownLevel > 0.95f ? pflui::meterHot : pflui::meter);
    g.fillRect (meterArea.withWidth (meterArea.getWidth() * shownLevel));

    g.setColour (pflOn ? Colours::black : pflui::dimText);
    g.setFont (FontOptions (14.0f, Font::bold));
    g.drawFittedText (name, r.reduced (6.0f, 4.0f).toNearestInt(), Justification::centred, 2, 0.8f);
}

//==============================================================================
void LevelMeter::setLevel (float linear)
{
    const float f = pflui::levelToFraction (linear);

    if (std::abs (f - level) > 0.01f)
    {
        level = f;
        repaint();
    }
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (level > 0.95f ? pflui::meterHot : pflui::meter);
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * level), 3.0f);
}

//==============================================================================
ChannelPanel::ChannelPanel (PflAudioProcessor& p) : proc (p)
{
    pflui::styleLabel (nameLabel, 13.0f, pflui::dimText);
    nameLabel.setText ("Nome no painel do Monitor (vazio = nome do canal)", dontSendNotification);
    addAndMakeVisible (nameLabel);

    nameEditor.setFont (FontOptions (15.0f));
    nameEditor.setText (proc.getCustomName(), false);
    nameEditor.setColour (TextEditor::backgroundColourId, pflui::panel);
    nameEditor.setColour (TextEditor::textColourId, pflui::text);
    nameEditor.setColour (TextEditor::outlineColourId, pflui::tileOff);
    nameEditor.onTextChange = [this] { proc.setCustomName (nameEditor.getText()); };
    addAndMakeVisible (nameEditor);

    lampLabel.setFont (FontOptions (20.0f, Font::bold));
    lampLabel.setJustificationType (Justification::centred);
    addAndMakeVisible (lampLabel);

    addAndMakeVisible (meter);

    pflui::styleLabel (statusLabel, 13.0f, pflui::text);
    statusLabel.setJustificationType (Justification::topLeft);
    statusLabel.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (statusLabel);

    pflui::styleLabel (hintLabel, 12.0f, pflui::dimText);
    hintLabel.setText (pflui::u ("Plugin ligado = canal em PFL. Desligado = sem PFL.\nUse no ÚLTIMO insert do canal; o áudio do canal passa intacto."), dontSendNotification);
    hintLabel.setJustificationType (Justification::topLeft);
    addAndMakeVisible (hintLabel);

    refresh();
}

void ChannelPanel::paint (Graphics& g)
{
    g.fillAll (pflui::background);
}

void ChannelPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    nameLabel.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    nameEditor.setBounds (r.removeFromTop (28));
    r.removeFromTop (10);
    lampLabel.setBounds (r.removeFromTop (52));
    r.removeFromTop (8);
    meter.setBounds (r.removeFromTop (8));
    r.removeFromTop (8);
    statusLabel.setBounds (r.removeFromTop (34));
    hintLabel.setBounds (r.removeFromTop (36));
}

void ChannelPanel::refresh()
{
    const bool live = proc.isLive();

    if ((int) live != lampState)
    {
        lampState = (int) live;
        lampLabel.setText (live ? "EM PFL" : "SEM PFL (plugin desligado)", dontSendNotification);
        lampLabel.setColour (Label::backgroundColourId, live ? pflui::orange : pflui::tileOff);
        lampLabel.setColour (Label::textColourId, live ? Colours::black : pflui::dimText);
    }

    meter.setLevel (live ? proc.getLevel() : 0.0f);

    const auto placeholder = proc.getTrackName().isNotEmpty() ? proc.getTrackName() : proc.getDisplayName();
    if (placeholder != lastPlaceholder)
    {
        lastPlaceholder = placeholder;
        nameEditor.setTextToShowWhenEmpty (placeholder, pflui::dimText);
    }

    auto& reg = pfl::registry();
    String status;

    if (proc.getSlot() < 0)
        status = "Limite de canais atingido (" + String (pfl::kMaxSlots) + ").";
    else if (reg.monitorCount.load() <= 0)
        status = pflui::u ("Falta o Monitor: crie o aux de monitor, mande a LIVE para ele e ponha um PFL Solo (função Monitor) nesse aux.");
    else
        status = "Monitor conectado.";

    statusLabel.setText (status, dontSendNotification);
}

//==============================================================================
MonitorPanel::MonitorPanel (PflAudioProcessor& p) : proc (p)
{
    pflui::styleLabel (statusLabel, 18.0f, pflui::text, true);
    addAndMakeVisible (statusLabel);

    pflui::styleLabel (infoLabel, 12.0f, pflui::dimText);
    addAndMakeVisible (infoLabel);

    pflui::styleLabel (diagLabel, 11.0f, pflui::dimText.withAlpha (0.7f));
    addAndMakeVisible (diagLabel);

    pflui::styleLabel (hintLabel, 12.0f, pflui::dimText);
    hintLabel.setText (pflui::u ("Para ouvir um canal, ligue o PFL Solo no insert dele; desligue para sair do PFL. Aqui é só para conferir."), dontSendNotification);
    addAndMakeVisible (hintLabel);

    sortButton.setColour (ToggleButton::textColourId, pflui::text);
    sortButton.setColour (ToggleButton::tickColourId, pflui::orange);
    sortButton.onClick = [this] { rebuildTilesIfNeeded(); };
    addAndMakeVisible (sortButton);

    pflui::styleLabel (pflLevelLabel, 13.0f, pflui::dimText);
    pflLevelLabel.setText ("Volume do PFL", dontSendNotification);
    addAndMakeVisible (pflLevelLabel);

    pflui::styleLabel (programLabel, 13.0f, pflui::dimText);
    programLabel.setText ("Programa durante o PFL", dontSendNotification);
    programLabel.setTooltip ("Quanto do programa (o que chega no aux MON) continua tocando enquanto houver PFL ligado.");
    addAndMakeVisible (programLabel);

    for (auto* s : { &pflLevelSlider, &programSlider })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 74, 22);
        s->setColour (Slider::thumbColourId, pflui::orange);
        s->setColour (Slider::trackColourId, pflui::orange.withAlpha (0.5f));
        s->setColour (Slider::textBoxTextColourId, pflui::text);
        s->setColour (Slider::textBoxOutlineColourId, pflui::tileOff);
        addAndMakeVisible (*s);
    }

    pflLevelAttach  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "pflLevel", pflLevelSlider);
    programAttach   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "program", programSlider);

    viewport.setViewedComponent (&tileHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    refresh();
}

void MonitorPanel::paint (Graphics& g)
{
    g.fillAll (pflui::background);

    auto lamp = statusLabel.getBounds().expanded (8, 4).toFloat();
    g.setColour (activeCount > 0 ? pflui::orange.withAlpha (0.25f) : pflui::panel);
    g.fillRoundedRectangle (lamp, 6.0f);
}

void MonitorPanel::resized()
{
    auto r = getLocalBounds().reduced (12);

    auto row1 = r.removeFromTop (32);
    sortButton.setBounds (row1.removeFromRight (110));
    row1.removeFromRight (12);
    statusLabel.setBounds (row1.reduced (8, 0));

    r.removeFromTop (12);
    auto row2 = r.removeFromTop (26);
    auto half = row2.getWidth() / 2;
    auto left = row2.removeFromLeft (half - 8);
    row2.removeFromLeft (16);
    pflLevelLabel.setBounds (left.removeFromLeft (110));
    pflLevelSlider.setBounds (left);
    programLabel.setBounds (row2.removeFromLeft (160));
    programSlider.setBounds (row2);

    r.removeFromTop (6);
    hintLabel.setBounds (r.removeFromTop (18));
    infoLabel.setBounds (r.removeFromTop (18));
    diagLabel.setBounds (r.removeFromTop (16));
    r.removeFromTop (6);

    viewport.setBounds (r);
    layoutTiles();
}

void MonitorPanel::rebuildTilesIfNeeded()
{
    auto& reg = pfl::registry();

    struct Entry { int slot; uint32_t serial; String name; };
    Array<Entry> entries;

    for (int i = 0; i < pfl::kMaxSlots; ++i)
    {
        auto& s = reg.slots[i];

        if (s.claimed.load() != 1)
            continue;

        auto name = String::fromUTF8 (s.name);
        if (name.isEmpty())
            name = "Canal " + String (i + 1);

        entries.add ({ i, s.serial.load(), name });
    }

    const bool az = sortButton.getToggleState();
    std::sort (entries.begin(), entries.end(), [az] (const Entry& a, const Entry& b)
    {
        if (az)
        {
            const int c = a.name.compareNatural (b.name);
            if (c != 0) return c < 0;
        }
        return a.serial < b.serial;
    });

    String sig (az ? "az|" : "load|");
    for (auto& e : entries)
        sig << e.slot << ':' << (int) e.serial << ':' << e.name << '|';

    if (sig == tileSignature)
        return;

    tileSignature = sig;
    tiles.clear();

    for (auto& e : entries)
    {
        auto* t = tiles.add (new ChannelTile (e.slot, e.serial, e.name));
        tileHolder.addAndMakeVisible (t);
    }

    layoutTiles();
}

void MonitorPanel::layoutTiles()
{
    const int w = 124, h = 60, gap = 6;
    const int width = jmax (w + 2 * gap, viewport.getMaximumVisibleWidth());
    const int cols = jmax (1, (width - gap) / (w + gap));
    const int rows = (tiles.size() + cols - 1) / cols;

    tileHolder.setSize (width, jmax (1, rows * (h + gap) + gap));

    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setBounds (gap + (i % cols) * (w + gap), gap + (i / cols) * (h + gap), w, h);
}

void MonitorPanel::refresh()
{
    rebuildTilesIfNeeded();

    const auto now = PflAudioProcessor::wallClockNs();
    auto& reg = pfl::registry();
    StringArray on;

    for (auto* t : tiles)
    {
        t->refresh (now);
        if (t->isOn())
            on.add (t->name);
    }

    const int newCount = on.size();
    String status;

    if (newCount == 0)
        status = "Sem PFL: tocando o programa";
    else if (newCount <= 3)
        status = "PFL: " + on.joinIntoString (", ");
    else
        status = "PFL: " + String (newCount) + " canais";

    statusLabel.setText (status, dontSendNotification);
    statusLabel.setColour (Label::textColourId, newCount > 0 ? pflui::orange : pflui::text);

    // Aux de monitor montado direito? (processado pelo Logic e recebendo a LIVE)
    String setupWarning;
    const auto lastProc = proc.getMonitorLastProcessNs();
    if (lastProc == 0 || now - lastProc > 600'000'000)
        setupWarning = pflui::u ("Este aux não está sendo processado pelo Logic. Mande a LIVE para ele (envio ativo) e tire o mute dele.");
    else if (now - proc.getMonitorLastSignalNs() > 2'000'000'000)
        setupWarning = pflui::u ("Não está chegando nada neste aux. Mande a LIVE para ele (envio ativo, em 0 dB).");

    if (setupWarning != shownSetupWarning)
    {
        shownSetupWarning = setupWarning;
        hintLabel.setText (setupWarning.isNotEmpty() ? setupWarning
                                                     : pflui::u ("Para ouvir um canal, ligue o PFL Solo no insert dele; desligue para sair do PFL. Aqui é só para conferir."),
                           dontSendNotification);
        hintLabel.setColour (Label::textColourId, setupWarning.isNotEmpty() ? pflui::orange : pflui::dimText);
    }

    if (newCount != activeCount)
    {
        activeCount = newCount;
        repaint();
    }

    const double sr = proc.getCurrentSampleRate();
    const auto& mx = proc.getMixer();
    const double ms = 1000.0 * mx.delayFrames() / (sr > 0 ? sr : 48000.0);

    // Diagnóstico: diferença de relógio (canal -> Monitor) de cada canal em PFL.
    // Canais alinhados entre si têm a mesma diferença (a menos de blocos inteiros).
    String diag;
    bool sameClock = true;
    int firstPhase = INT_MIN;

    for (auto* t : tiles)
    {
        if (! t->isOn())
            continue;

        const int dt = mx.slotDt (t->slot);
        const int blk = jmax (1, mx.slotBlock (t->slot));
        const int phase = ((dt % blk) + blk) % blk;

        if (firstPhase == INT_MIN) firstPhase = phase;
        else if (phase != firstPhase) sameClock = false;

        if (diag.length() < 200)
            diag << t->name << ": " << dt << "  ";
    }

    String sync;
    if (mx.clockKindUsed() == 0)
        sync = pflui::u ("aproximada (sem relógio do Logic)");
    else if (! sameClock)
        sync = pflui::u ("ATENÇÃO: canais com relógios diferentes");
    else
        sync = pflui::u ("exata (relógio do Logic")
             + (mx.clockKindUsed() == 1 ? pflui::u (", host)") : pflui::u (", amostras)"));

    diagLabel.setText (pflui::u ("bloco do Monitor: ") + String (mx.monitorBlock())
                       + (diag.isNotEmpty() ? pflui::u ("  |  diferença de relógio: ") + diag : String()),
                       dontSendNotification);

    String info;
    info << tiles.size() << (tiles.size() == 1 ? " canal" : " canais")
         << "  |  atraso do PFL: " << String (ms, 1) << " ms"
         << "  |  sincronia: " << sync;

    if (reg.monitorCount.load() > 1)
        info << pflui::u ("  |  atenção: ") << reg.monitorCount.load() << " Monitores abertos";

    infoLabel.setText (info, dontSendNotification);
}

//==============================================================================
PflEditor::PflEditor (PflAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    pflui::styleLabel (modeLabel, 14.0f, pflui::dimText);
    modeLabel.setText (pflui::u ("Função:"), dontSendNotification);
    addAndMakeVisible (modeLabel);

    modeBox.addItem (pflui::u ("Canal (último insert do canal)"), 1);
    modeBox.addItem ("Monitor (aux MON)", 2);
    modeBox.setColour (ComboBox::backgroundColourId, pflui::panel);
    modeBox.setColour (ComboBox::textColourId, pflui::text);
    modeBox.setColour (ComboBox::outlineColourId, pflui::tileOff);
    addAndMakeVisible (modeBox);
    modeAttach = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "mode", modeBox);

    setSize (380, 330);
    showMode (jmax (0, proc.getActiveMode()));
    startTimerHz (15);
}

PflEditor::~PflEditor()
{
    stopTimer();
}

void PflEditor::paint (Graphics& g)
{
    g.fillAll (pflui::background);
    g.setColour (pflui::panel);
    g.fillRect (getLocalBounds().removeFromTop (44));
}

void PflEditor::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (44).reduced (12, 8);
    modeLabel.setBounds (header.removeFromLeft (60));
    modeBox.setBounds (header.removeFromLeft (260));

    if (channelPanel != nullptr) channelPanel->setBounds (r);
    if (monitorPanel != nullptr) monitorPanel->setBounds (r);
}

void PflEditor::showMode (int mode)
{
    shownMode = mode;
    channelPanel.reset();
    monitorPanel.reset();

    if (mode == PflAudioProcessor::modeMonitor)
    {
        monitorPanel = std::make_unique<MonitorPanel> (proc);
        addAndMakeVisible (*monitorPanel);
        setResizable (true, true);
        setResizeLimits (560, 380, 1800, 1400);
        setSize (840, 600);
    }
    else
    {
        channelPanel = std::make_unique<ChannelPanel> (proc);
        addAndMakeVisible (*channelPanel);
        setResizable (false, false);
        setSize (380, 330);
    }

    resized();
}

void PflEditor::timerCallback()
{
    const int mode = proc.getActiveMode();

    if (mode >= 0 && mode != shownMode)
        showMode (mode);

    if (channelPanel != nullptr) channelPanel->refresh();
    if (monitorPanel != nullptr) monitorPanel->refresh();
}
