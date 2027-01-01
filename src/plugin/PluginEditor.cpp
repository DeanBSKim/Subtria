#include "plugin/PluginEditor.h"
#include "dsp/Parameters.h"

#include <algorithm>
#include <cmath>

namespace subtria::plugin
{

namespace
{

constexpr float kMeterFloorDb = -60.0f;
constexpr float kMeterCeilDb = 0.0f;
constexpr float kMeterDecayDbPerTick = 0.8f; // ~24 dB/s at 30 Hz
constexpr float kClipThresholdDb = -0.1f;

const juce::Colour kBgColour(0xff14161a);
const juce::Colour kPanelColour(0xff1d2128);
const juce::Colour kBorderColour(0xff2f3540);
const juce::Colour kTextColour(0xffedf0f5);
const juce::Colour kMutedTextColour(0xff9aa3b2);
const juce::Colour kAccentColour(0xff4da3ff);
const juce::Colour kBypassActiveColour(0xffd96b43);
const juce::Colour kMeterSafeColour(0xff3bc27a);
const juce::Colour kMeterHotColour(0xfff0b441);
const juce::Colour kMeterClipColour(0xffe05252);

float dbToNormalized(float db) noexcept
{
    return std::clamp((db - kMeterFloorDb) / (kMeterCeilDb - kMeterFloorDb), 0.0f, 1.0f);
}

void configureRotarySlider(juce::Slider& slider)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 96, 24);
    slider.setDoubleClickReturnValue(true, static_cast<double>(dsp::kDefaultGainDb));
    slider.setColour(juce::Slider::rotarySliderFillColourId, kAccentColour);
    slider.setColour(juce::Slider::rotarySliderOutlineColourId, kBorderColour);
    slider.setColour(juce::Slider::thumbColourId, kTextColour);
    slider.setColour(juce::Slider::textBoxTextColourId, kTextColour);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, kPanelColour);
    slider.setColour(juce::Slider::textBoxOutlineColourId, kBorderColour);
}

} // namespace

LevelMeterComponent::LevelMeterComponent(juce::String title)
    : title_(std::move(title))
{
}

void LevelMeterComponent::updateLevels(int activeChannels, float leftLinear, float rightLinear)
{
    activeChannels_ = std::clamp(activeChannels, 1, dsp::kMaxChannels);
    const std::array<float, 2> linear{leftLinear, rightLinear};

    for (std::size_t ch = 0u; ch < 2u; ++ch)
    {
        const float rawDb = dsp::linearToDb(linear[ch], kMeterFloorDb);
        const float clampedDb = std::clamp(rawDb, kMeterFloorDb, 6.0f);
        if (clampedDb >= displayDb_[ch])
            displayDb_[ch] = clampedDb;
        else
            displayDb_[ch] = std::max(kMeterFloorDb, displayDb_[ch] - kMeterDecayDbPerTick);

        clipped_[ch] = (rawDb >= kClipThresholdDb);
    }

    repaint();
}

void LevelMeterComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(kPanelColour);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(kBorderColour);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    g.setColour(kMutedTextColour);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawFittedText(title_, getLocalBounds().removeFromTop(20), juce::Justification::centred, 1);

    const auto meterArea = getLocalBounds().reduced(10, 24).withTrimmedBottom(2);
    const int numBars = std::clamp(activeChannels_, 1, 2);
    const int gap = 4;
    const int barWidth = (numBars == 1) ? std::min(22, meterArea.getWidth())
                                        : std::max(6, (meterArea.getWidth() - gap) / 2);
    const int totalBarsWidth = numBars * barWidth + (numBars - 1) * gap;
    const int startX = meterArea.getX() + (meterArea.getWidth() - totalBarsWidth) / 2;

    float maxDb = kMeterFloorDb;
    for (int ch = 0; ch < numBars; ++ch)
    {
        const std::size_t idx = static_cast<std::size_t>(ch);
        maxDb = std::max(maxDb, displayDb_[idx]);

        const auto barRect = juce::Rectangle<int>(startX + ch * (barWidth + gap),
                                                  meterArea.getY(),
                                                  barWidth,
                                                  meterArea.getHeight());
        g.setColour(kBgColour);
        g.fillRoundedRectangle(barRect.toFloat(), 2.0f);

        const float norm = dbToNormalized(displayDb_[idx]);
        if (norm > 0.0f)
        {
            const int fillHeight = std::max(1, static_cast<int>(std::lround(norm * static_cast<float>(barRect.getHeight()))));
            const auto fillRect = barRect.withTop(barRect.getBottom() - fillHeight);
            const juce::Colour fillColour = clipped_[idx] ? kMeterClipColour
                                          : (displayDb_[idx] > -6.0f ? kMeterHotColour : kMeterSafeColour);
            g.setColour(fillColour);
            g.fillRoundedRectangle(fillRect.toFloat(), 2.0f);
        }

        if (clipped_[idx])
        {
            g.setColour(kMeterClipColour);
            g.fillRect(barRect.getX(), barRect.getY(), barRect.getWidth(), 3);
        }
    }

    const juce::String dbText = (maxDb <= kMeterFloorDb + 0.05f)
                                  ? juce::String("-inf")
                                  : (juce::String(maxDb, 1) + " dB");
    g.setColour(kTextColour);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    g.drawFittedText(dbText, getLocalBounds().removeFromBottom(20), juce::Justification::centred, 1);
}

SubtriaAudioProcessorEditor::SubtriaAudioProcessorEditor(SubtriaAudioProcessor& proc)
    : AudioProcessorEditor(&proc),
      processor_(proc),
      inputTrimAttachment_(proc.getValueTreeState(), dsp::kInputTrimParamId, inputTrimSlider_),
      outputAttachment_(proc.getValueTreeState(), dsp::kOutputParamId, outputSlider_),
      bypassAttachment_(proc.getValueTreeState(), dsp::kBypassParamId, bypassButton_)
{
    titleLabel_.setText("SUBTRIA", juce::dontSendNotification);
    titleLabel_.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    titleLabel_.setColour(juce::Label::textColourId, kTextColour);
    addAndMakeVisible(titleLabel_);

    stageLabel_.setText("Stage 1 - Linear Path", juce::dontSendNotification);
    stageLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
    stageLabel_.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(stageLabel_);

    bypassButton_.setButtonText("BYPASS");
    bypassButton_.setClickingTogglesState(true);
    bypassButton_.setColour(juce::ToggleButton::textColourId, kTextColour);
    bypassButton_.setColour(juce::ToggleButton::tickColourId, kBypassActiveColour);
    bypassButton_.setColour(juce::ToggleButton::tickDisabledColourId, kBorderColour);
    addAndMakeVisible(bypassButton_);

    inputLabel_.setText("INPUT TRIM", juce::dontSendNotification);
    inputLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    inputLabel_.setJustificationType(juce::Justification::centred);
    inputLabel_.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(inputLabel_);

    configureRotarySlider(inputTrimSlider_);
    addAndMakeVisible(inputTrimSlider_);

    outputLabel_.setText("OUTPUT", juce::dontSendNotification);
    outputLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    outputLabel_.setJustificationType(juce::Justification::centred);
    outputLabel_.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(outputLabel_);

    configureRotarySlider(outputSlider_);
    addAndMakeVisible(outputSlider_);

    addAndMakeVisible(inputMeter_);
    addAndMakeVisible(outputMeter_);

    statusLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
    statusLabel_.setJustificationType(juce::Justification::centred);
    statusLabel_.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(statusLabel_);

    setSize(480, 270);
    timerCallback();
    startTimerHz(30);
}

SubtriaAudioProcessorEditor::~SubtriaAudioProcessorEditor()
{
    stopTimer();
}

void SubtriaAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBgColour);

    auto headerRect = getLocalBounds().removeFromTop(48).toFloat();
    g.setColour(kPanelColour);
    g.fillRect(headerRect);
    g.setColour(kBorderColour);
    g.drawLine(0.0f, headerRect.getBottom(), headerRect.getRight(), headerRect.getBottom(), 1.0f);

    auto footerRect = getLocalBounds().removeFromBottom(28).toFloat();
    g.setColour(kPanelColour);
    g.fillRect(footerRect);
    g.setColour(kBorderColour);
    g.drawLine(0.0f, footerRect.getY(), footerRect.getRight(), footerRect.getY(), 1.0f);
}

void SubtriaAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop(48).reduced(16, 8);
    bypassButton_.setBounds(header.removeFromRight(92));
    titleLabel_.setBounds(header.removeFromLeft(110));
    stageLabel_.setBounds(header.reduced(4, 0));

    auto footer = bounds.removeFromBottom(28).reduced(12, 4);
    statusLabel_.setBounds(footer);

    auto content = bounds.reduced(18, 14);
    auto leftColumn = content.removeFromLeft(130);
    auto rightColumn = content.removeFromRight(130);
    auto centerArea = content.reduced(14, 0);

    inputLabel_.setBounds(leftColumn.removeFromTop(20));
    inputTrimSlider_.setBounds(leftColumn);

    outputLabel_.setBounds(rightColumn.removeFromTop(20));
    outputSlider_.setBounds(rightColumn);

    const int meterGap = 12;
    const int meterWidth = (centerArea.getWidth() - meterGap) / 2;
    inputMeter_.setBounds(centerArea.removeFromLeft(meterWidth));
    centerArea.removeFromLeft(meterGap);
    outputMeter_.setBounds(centerArea);
}

void SubtriaAudioProcessorEditor::timerCallback()
{
    const int channels = std::clamp(processor_.getPublishedChannelCount(), 1, dsp::kMaxChannels);
    const float inL = processor_.consumeInputPeakLinear(0);
    const float inR = (channels > 1) ? processor_.consumeInputPeakLinear(1) : inL;
    const float outL = processor_.consumeOutputPeakLinear(0);
    const float outR = (channels > 1) ? processor_.consumeOutputPeakLinear(1) : outL;

    inputMeter_.updateLevels(channels, inL, inR);
    outputMeter_.updateLevels(channels, outL, outR);

    const juce::String chText = (channels == 1) ? "Mono" : "Stereo";
    const double srKhz = processor_.getPublishedSampleRate() * 0.001;
    const int latency = processor_.getPublishedLatencySamples();
    statusLabel_.setText(chText + " | " + juce::String(srKhz, 1) + " kHz | Latency: "
                             + juce::String(latency) + " smp",
                         juce::dontSendNotification);
}

} // namespace subtria::plugin
