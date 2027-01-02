#pragma once

#include "plugin/PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace subtria::plugin
{

class LevelMeterComponent final : public juce::Component
{
public:
    explicit LevelMeterComponent(juce::String title);

    void updateLevels(int activeChannels, float leftLinear, float rightLinear);
    void paint(juce::Graphics& g) override;

private:
    juce::String title_;
    int activeChannels_ = 2;
    std::array<float, 2> displayDb_{-60.0f, -60.0f};
    std::array<bool, 2> clipped_{false, false};
};

class SubtriaAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit SubtriaAudioProcessorEditor(SubtriaAudioProcessor& proc);
    ~SubtriaAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct RotaryControl
    {
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void initRotaryControl(RotaryControl& ctrl, const char* labelText, const char* paramId,
                           double defaultValue, bool compact = false);
    void selectFromEditor(int index);
    void timerCallback() override;

    SubtriaAudioProcessor& processor_;

    // Header
    juce::Label titleLabel_;
    juce::ComboBox presetCombo_;
    juce::TextButton initButton_{"Init"};
    juce::TextButton revertButton_{"Revert"};
    juce::Label modifiedBadge_;
    juce::ToggleButton bypassButton_;

    // Input Scope
    RotaryControl inputTrimCtrl_;
    LevelMeterComponent inputMeter_{"IN (POST-TRIM)"};

    // Tone Scope (Preamp + Tone EQ + Preset Level)
    juce::Label preampSectionLabel_;
    juce::Label eqSectionLabel_;
    RotaryControl driveCtrl_;
    RotaryControl blendCtrl_;
    RotaryControl punchCtrl_;
    RotaryControl harmonicsCtrl_;
    RotaryControl touchCtrl_;
    RotaryControl lowProtectCtrl_;
    RotaryControl bassCtrl_;
    RotaryControl contourCtrl_;
    RotaryControl trebleCtrl_;
    RotaryControl midFreqCtrl_;
    RotaryControl midQCtrl_;
    RotaryControl presetLevelCtrl_;

    // Global / Output Scope
    juce::ToggleButton globalEqToggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> globalEqAttachment_;
    RotaryControl globalLowCutCtrl_;
    RotaryControl globalLowFreqCtrl_;
    RotaryControl globalLowDbCtrl_;
    RotaryControl globalHighFreqCtrl_;
    RotaryControl globalHighDbCtrl_;
    RotaryControl outputCtrl_;
    LevelMeterComponent outputMeter_{"OUT"};

    juce::Label statusLabel_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SubtriaAudioProcessorEditor)
};

} // namespace subtria::plugin
