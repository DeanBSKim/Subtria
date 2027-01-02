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
const juce::Colour kHeaderColour(0xff181b21);
const juce::Colour kBorderColour(0xff2f3540);
const juce::Colour kTextColour(0xffedf0f5);
const juce::Colour kMutedTextColour(0xff9aa3b2);
const juce::Colour kAccentColour(0xff4da3ff);
const juce::Colour kModifiedColour(0xfff0b441);
const juce::Colour kBypassActiveColour(0xffd96b43);
const juce::Colour kMeterSafeColour(0xff3bc27a);
const juce::Colour kMeterHotColour(0xfff0b441);
const juce::Colour kMeterClipColour(0xffe05252);

float dbToNormalized(float db) noexcept
{
    return std::clamp((db - kMeterFloorDb) / (kMeterCeilDb - kMeterFloorDb), 0.0f, 1.0f);
}

void drawPanel(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title)
{
    const auto f = area.toFloat();
    g.setColour(kPanelColour);
    g.fillRoundedRectangle(f, 6.0f);
    g.setColour(kBorderColour);
    g.drawRoundedRectangle(f.reduced(0.5f), 6.0f, 1.0f);

    g.setColour(kMutedTextColour);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawFittedText(title, area.reduced(8, 5).removeFromTop(16), juce::Justification::centredLeft, 1);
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
            displayDb_[ch] = std::max(clampedDb, displayDb_[ch] - kMeterDecayDbPerTick);

        clipped_[ch] = (rawDb >= kClipThresholdDb);
    }

    repaint();
}

void LevelMeterComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(kHeaderColour);
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(kBorderColour);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);

    g.setColour(kMutedTextColour);
    g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
    g.drawFittedText(title_, getLocalBounds().removeFromTop(18), juce::Justification::centred, 1);

    const auto meterArea = getLocalBounds().reduced(8, 20).withTrimmedBottom(2);
    const int numBars = std::clamp(activeChannels_, 1, 2);
    const int gap = 4;
    const int barWidth = (numBars == 1) ? std::min(18, meterArea.getWidth())
                                        : std::max(5, (meterArea.getWidth() - gap) / 2);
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
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::plain)));
    g.drawFittedText(dbText, getLocalBounds().removeFromBottom(18), juce::Justification::centred, 1);
}

void SubtriaAudioProcessorEditor::initRotaryControl(RotaryControl& ctrl,
                                                    const char* labelText,
                                                    const char* paramId,
                                                    double defaultValue,
                                                    bool compact)
{
    ctrl.label.setText(labelText, juce::dontSendNotification);
    ctrl.label.setFont(juce::Font(juce::FontOptions(compact ? 9.5f : 10.0f, juce::Font::bold)));
    ctrl.label.setJustificationType(juce::Justification::centred);
    ctrl.label.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(ctrl.label);

    ctrl.slider.setSliderStyle(compact ? juce::Slider::LinearHorizontal
                                       : juce::Slider::RotaryHorizontalVerticalDrag);
    ctrl.slider.setTextBoxStyle(compact ? juce::Slider::TextBoxRight : juce::Slider::TextBoxBelow,
                                false,
                                compact ? 54 : 60,
                                18);
    ctrl.slider.setDoubleClickReturnValue(true, defaultValue);
    ctrl.slider.setColour(juce::Slider::rotarySliderFillColourId, kAccentColour);
    ctrl.slider.setColour(juce::Slider::rotarySliderOutlineColourId, kBorderColour);
    ctrl.slider.setColour(juce::Slider::trackColourId, kAccentColour);
    ctrl.slider.setColour(juce::Slider::backgroundColourId, kBgColour);
    ctrl.slider.setColour(juce::Slider::thumbColourId, kTextColour);
    ctrl.slider.setColour(juce::Slider::textBoxTextColourId, kTextColour);
    ctrl.slider.setColour(juce::Slider::textBoxBackgroundColourId, kHeaderColour);
    ctrl.slider.setColour(juce::Slider::textBoxOutlineColourId, kBorderColour);
    addAndMakeVisible(ctrl.slider);

    ctrl.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor_.getValueTreeState(), paramId, ctrl.slider);
}

SubtriaAudioProcessorEditor::SubtriaAudioProcessorEditor(SubtriaAudioProcessor& proc)
    : AudioProcessorEditor(&proc),
      processor_(proc)
{
    titleLabel_.setText("SUBTRIA", juce::dontSendNotification);
    titleLabel_.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    titleLabel_.setColour(juce::Label::textColourId, kTextColour);
    addAndMakeVisible(titleLabel_);

    for (int i = 0; i < processor_.getNumFactoryPresets(); ++i)
        presetCombo_.addItem(processor_.getFactoryPresetName(i), i + 1);
    presetCombo_.setTextWhenNothingSelected("User Tone");
    presetCombo_.onChange = [this]()
    {
        const int selectedId = presetCombo_.getSelectedId();
        if (selectedId >= 1)
            selectFromEditor(selectedId - 1);
    };
    addAndMakeVisible(presetCombo_);

    initButton_.onClick = [this]()
    {
        selectFromEditor(static_cast<int>(dsp::kInitPresetIndex));
    };
    addAndMakeVisible(initButton_);

    // Selecting the same item in a ComboBox does not fire onChange.
    revertButton_.onClick = [this]()
    {
        const int index = processor_.getPublishedPresetIndex();
        if (index >= 0)
            selectFromEditor(index);
    };
    addAndMakeVisible(revertButton_);

    modifiedBadge_.setText("*", juce::dontSendNotification);
    modifiedBadge_.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
    modifiedBadge_.setJustificationType(juce::Justification::centred);
    modifiedBadge_.setColour(juce::Label::textColourId, kModifiedColour);
    addAndMakeVisible(modifiedBadge_);

    bypassButton_.setButtonText("BYPASS");
    bypassButton_.setClickingTogglesState(true);
    bypassButton_.setColour(juce::ToggleButton::textColourId, kTextColour);
    bypassButton_.setColour(juce::ToggleButton::tickColourId, kBypassActiveColour);
    bypassButton_.setColour(juce::ToggleButton::tickDisabledColourId, kBorderColour);
    addAndMakeVisible(bypassButton_);
    bypassAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor_.getValueTreeState(), dsp::kBypassParamId, bypassButton_);

    // Input Scope
    initRotaryControl(inputTrimCtrl_, "TRIM", dsp::kInputTrimParamId, dsp::kDefaultGainDb);
    addAndMakeVisible(inputMeter_);

    // Tone Scope
    preampSectionLabel_.setText("PREAMP", juce::dontSendNotification);
    preampSectionLabel_.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    preampSectionLabel_.setColour(juce::Label::textColourId, kAccentColour);
    addAndMakeVisible(preampSectionLabel_);

    eqSectionLabel_.setText("TONE EQ & PRESET LEVEL", juce::dontSendNotification);
    eqSectionLabel_.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    eqSectionLabel_.setColour(juce::Label::textColourId, kAccentColour);
    addAndMakeVisible(eqSectionLabel_);

    initRotaryControl(driveCtrl_, "DRIVE", dsp::kPreampDriveParamId, dsp::kDefaultUnit);
    initRotaryControl(blendCtrl_, "BLEND", dsp::kPreampBlendParamId, dsp::kDefaultUnit);
    initRotaryControl(punchCtrl_, "PUNCH", dsp::kPreampPunchParamId, dsp::kDefaultUnit);
    initRotaryControl(harmonicsCtrl_, "HARM", dsp::kPreampHarmonicsParamId, dsp::kDefaultUnit);
    initRotaryControl(touchCtrl_, "TOUCH", dsp::kPreampTouchParamId, dsp::kDefaultUnit);
    initRotaryControl(lowProtectCtrl_, "LOW PROT", dsp::kPreampLowProtectHzParamId, dsp::kDefaultLowProtectHz);

    initRotaryControl(bassCtrl_, "BASS", dsp::kEqBassDbParamId, dsp::kDefaultEqDb);
    initRotaryControl(contourCtrl_, "CONTOUR", dsp::kEqContourDbParamId, dsp::kDefaultEqDb);
    initRotaryControl(trebleCtrl_, "TREBLE", dsp::kEqTrebleDbParamId, dsp::kDefaultEqDb);
    initRotaryControl(midFreqCtrl_, "MID FREQ", dsp::kEqMidFreqHzParamId, dsp::kDefaultMidFreqHz);
    initRotaryControl(midQCtrl_, "MID Q", dsp::kEqMidQParamId, dsp::kDefaultMidQ);
    initRotaryControl(presetLevelCtrl_, "PRESET LVL", dsp::kPresetLevelDbParamId, dsp::kDefaultPresetLevelDb);

    // Global / Output Scope
    globalEqToggle_.setButtonText("GLOBAL EQ");
    globalEqToggle_.setClickingTogglesState(true);
    globalEqToggle_.setColour(juce::ToggleButton::textColourId, kTextColour);
    globalEqToggle_.setColour(juce::ToggleButton::tickColourId, kAccentColour);
    addAndMakeVisible(globalEqToggle_);
    globalEqAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor_.getValueTreeState(), dsp::kGlobalEqEnabledParamId, globalEqToggle_);

    initRotaryControl(globalLowCutCtrl_, "HPF", dsp::kGlobalLowCutHzParamId, dsp::kDefaultGlobalLowCutHz, true);
    initRotaryControl(globalLowFreqCtrl_, "LOW HZ", dsp::kGlobalEqLowFreqHzParamId, dsp::kDefaultGlobalLowFreqHz, true);
    initRotaryControl(globalLowDbCtrl_, "LOW DB", dsp::kGlobalEqLowDbParamId, dsp::kDefaultEqDb, true);
    initRotaryControl(globalHighFreqCtrl_, "HI HZ", dsp::kGlobalEqHighFreqHzParamId, dsp::kDefaultGlobalHighFreqHz, true);
    initRotaryControl(globalHighDbCtrl_, "HI DB", dsp::kGlobalEqHighDbParamId, dsp::kDefaultEqDb, true);
    initRotaryControl(outputCtrl_, "MASTER", dsp::kOutputParamId, dsp::kDefaultGainDb);
    addAndMakeVisible(outputMeter_);

    statusLabel_.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::plain)));
    statusLabel_.setJustificationType(juce::Justification::centred);
    statusLabel_.setColour(juce::Label::textColourId, kMutedTextColour);
    addAndMakeVisible(statusLabel_);

    setSize(760, 466);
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
    g.setColour(kHeaderColour);
    g.fillRect(headerRect);
    g.setColour(kBorderColour);
    g.drawLine(0.0f, headerRect.getBottom(), headerRect.getRight(), headerRect.getBottom(), 1.0f);

    auto footerRect = getLocalBounds().removeFromBottom(28).toFloat();
    g.setColour(kHeaderColour);
    g.fillRect(footerRect);
    g.setColour(kBorderColour);
    g.drawLine(0.0f, footerRect.getY(), footerRect.getRight(), footerRect.getY(), 1.0f);

    auto body = getLocalBounds().withTrimmedTop(48).withTrimmedBottom(28).reduced(12, 10);
    auto inputPanel = body.removeFromLeft(126);
    body.removeFromLeft(10);
    auto globalPanel = body.removeFromRight(172);
    body.removeFromRight(10);
    auto tonePanel = body;

    drawPanel(g, inputPanel, "INPUT (KEPT)");
    drawPanel(g, tonePanel, "TONE PRESET (SWITCHED)");
    drawPanel(g, globalPanel, "GLOBAL / OUTPUT (KEPT)");
}

void SubtriaAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop(48).reduced(14, 9);
    titleLabel_.setBounds(header.removeFromLeft(106));
    presetCombo_.setBounds(header.removeFromLeft(140));
    header.removeFromLeft(8);
    modifiedBadge_.setBounds(header.removeFromLeft(16));
    revertButton_.setBounds(header.removeFromLeft(66));
    header.removeFromLeft(6);
    initButton_.setBounds(header.removeFromLeft(52));
    bypassButton_.setBounds(header.removeFromRight(90));

    auto footer = bounds.removeFromBottom(28).reduced(12, 4);
    statusLabel_.setBounds(footer);

    auto body = bounds.reduced(12, 10);
    auto inputPanel = body.removeFromLeft(126).reduced(10, 26);
    body.removeFromLeft(10);
    auto globalPanel = body.removeFromRight(172).reduced(10, 26);
    body.removeFromRight(10);
    auto tonePanel = body.reduced(10, 26);

    auto placeRotary = [](RotaryControl& ctrl, juce::Rectangle<int> cell)
    {
        ctrl.label.setBounds(cell.removeFromTop(16));
        ctrl.slider.setBounds(cell);
    };

    auto placeCompact = [](RotaryControl& ctrl, juce::Rectangle<int> row)
    {
        ctrl.label.setBounds(row.removeFromLeft(46));
        ctrl.slider.setBounds(row);
    };

    // Input Scope
    placeRotary(inputTrimCtrl_, inputPanel.removeFromTop(120));
    inputPanel.removeFromTop(10);
    inputMeter_.setBounds(inputPanel);

    // Tone Scope (2 rows x 6 rotary controls)
    preampSectionLabel_.setBounds(tonePanel.removeFromTop(18));
    auto row1 = tonePanel.removeFromTop(126);
    tonePanel.removeFromTop(10);
    eqSectionLabel_.setBounds(tonePanel.removeFromTop(18));
    auto row2 = tonePanel.removeFromTop(126);

    const std::array<RotaryControl*, 6> topRow{
        &driveCtrl_, &blendCtrl_, &punchCtrl_, &harmonicsCtrl_, &touchCtrl_, &lowProtectCtrl_
    };
    const std::array<RotaryControl*, 6> bottomRow{
        &bassCtrl_, &contourCtrl_, &trebleCtrl_, &midFreqCtrl_, &midQCtrl_, &presetLevelCtrl_
    };
    const int colWidth = tonePanel.getWidth() / 6;
    for (int i = 0; i < 6; ++i)
    {
        placeRotary(*topRow[static_cast<std::size_t>(i)], row1.removeFromLeft(colWidth).reduced(2, 0));
        placeRotary(*bottomRow[static_cast<std::size_t>(i)], row2.removeFromLeft(colWidth).reduced(2, 0));
    }

    // Global / Output Scope
    globalEqToggle_.setBounds(globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(4);
    placeCompact(globalLowCutCtrl_, globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(4);
    placeCompact(globalLowFreqCtrl_, globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(4);
    placeCompact(globalLowDbCtrl_, globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(4);
    placeCompact(globalHighFreqCtrl_, globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(4);
    placeCompact(globalHighDbCtrl_, globalPanel.removeFromTop(24));
    globalPanel.removeFromTop(10);

    auto bottomGlobal = globalPanel;
    auto meterCol = bottomGlobal.removeFromRight(62);
    bottomGlobal.removeFromRight(6);
    placeRotary(outputCtrl_, bottomGlobal);
    outputMeter_.setBounds(meterCol);
}

void SubtriaAudioProcessorEditor::selectFromEditor(int index)
{
    if (processor_.selectFactoryPreset(index))
        processor_.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}
                                         .withProgramChanged(true)
                                         .withNonParameterStateChanged(true));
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

    const int presetIdx = processor_.getPublishedPresetIndex();
    const int targetComboId = (presetIdx >= 0) ? (presetIdx + 1) : 0;
    if (presetCombo_.getSelectedId() != targetComboId)
        presetCombo_.setSelectedId(targetComboId, juce::dontSendNotification);

    const bool modified = processor_.isActivePresetModified();
    modifiedBadge_.setVisible(modified);
    revertButton_.setEnabled(modified && presetIdx >= 0);
    if (presetIdx < 0)
        presetCombo_.setTextWhenNothingSelected(processor_.getActivePresetName());

    const juce::String chText = (channels == 1) ? "Mono" : "Stereo";
    const double srKhz = processor_.getPublishedSampleRate() * 0.001;
    const int latency = processor_.getPublishedLatencySamples();
    statusLabel_.setText(chText + " | " + juce::String(srKhz, 1) + " kHz | Latency: "
                             + juce::String(latency) + " smp",
                         juce::dontSendNotification);
}

} // namespace subtria::plugin
