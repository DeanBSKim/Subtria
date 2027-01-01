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
    void timerCallback() override;

    SubtriaAudioProcessor& processor_;

    juce::Label titleLabel_;
    juce::Label stageLabel_;
    juce::ToggleButton bypassButton_;

    juce::Label inputLabel_;
    juce::Slider inputTrimSlider_;
    juce::Label outputLabel_;
    juce::Slider outputSlider_;

    LevelMeterComponent inputMeter_{"IN (POST-TRIM)"};
    LevelMeterComponent outputMeter_{"OUT"};

    juce::Label statusLabel_;

    juce::AudioProcessorValueTreeState::SliderAttachment inputTrimAttachment_;
    juce::AudioProcessorValueTreeState::SliderAttachment outputAttachment_;
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SubtriaAudioProcessorEditor)
};

} // namespace subtria::plugin
