#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace pflui
{
    const juce::Colour background { 0xff1d1f23 };
    const juce::Colour panel      { 0xff2a2d33 };
    const juce::Colour tileOff    { 0xff353941 };
    const juce::Colour orange     { 0xffff9f1a };
    const juce::Colour text       { 0xffe8e8e8 };
    const juce::Colour dimText    { 0xff9aa0a8 };
    const juce::Colour meter      { 0xff3ccf6e };
    const juce::Colour meterHot   { 0xffff4d4d };

    float levelToFraction (float linear);
}

//==============================================================================
// Um canal no painel do Monitor (só mostra; o PFL é o liga/desliga do insert).
class ChannelTile final : public juce::Component
{
public:
    ChannelTile (int slotIndex, uint32_t serial, juce::String name);

    void paint (juce::Graphics&) override;
    void refresh (int64_t nowNs);

    const int slot;
    const uint32_t serial;
    const juce::String name;
    bool isOn() const noexcept { return pflOn; }

private:
    bool  pflOn = false;
    float shownLevel = 0.0f;
};

//==============================================================================
class LevelMeter final : public juce::Component
{
public:
    void setLevel (float linear);
    void paint (juce::Graphics&) override;

private:
    float level = 0.0f;
};

//==============================================================================
class ChannelPanel final : public juce::Component
{
public:
    explicit ChannelPanel (PflAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

private:
    PflAudioProcessor& proc;
    juce::Label nameLabel, lampLabel, statusLabel, hintLabel;
    juce::TextEditor nameEditor;
    LevelMeter meter;
    int lampState = -1;
    juce::String lastPlaceholder;
};

//==============================================================================
class MonitorPanel final : public juce::Component
{
public:
    explicit MonitorPanel (PflAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

    juce::String getSetupWarning() const { return shownSetupWarning == "-" ? juce::String() : shownSetupWarning; }

private:
    juce::String shownSetupWarning { "-" };
    void rebuildTilesIfNeeded();
    void layoutTiles();

    PflAudioProcessor& proc;

    juce::Label statusLabel, infoLabel, hintLabel, diagLabel, pflLevelLabel, programLabel;
    juce::ToggleButton sortButton { "Ordem A-Z" };
    juce::Slider pflLevelSlider, programSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pflLevelAttach, programAttach;

    juce::Viewport viewport;
    juce::Component tileHolder;
    juce::OwnedArray<ChannelTile> tiles;
    juce::String tileSignature;
    int activeCount = 0;
};

//==============================================================================
class PflEditor final : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit PflEditor (PflAudioProcessor&);
    ~PflEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::String getSetupWarningForTest() const { return monitorPanel != nullptr ? monitorPanel->getSetupWarning() : juce::String ("(sem painel)"); }

private:
    void timerCallback() override;
    void showMode (int mode);

    PflAudioProcessor& proc;
    juce::Label modeLabel;
    juce::ComboBox modeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttach;

    std::unique_ptr<ChannelPanel> channelPanel;
    std::unique_ptr<MonitorPanel> monitorPanel;
    int shownMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PflEditor)
};
