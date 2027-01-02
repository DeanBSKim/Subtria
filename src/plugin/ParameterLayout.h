#pragma once

#include "dsp/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace subtria::plugin
{

inline float parseNumericWithSuffix(const juce::String& text,
                                    const char* suffix,
                                    float minVal,
                                    float maxVal,
                                    float fallback)
{
    juce::String cleaned = text.trim();
    if (suffix != nullptr && cleaned.endsWithIgnoreCase(suffix))
        cleaned = cleaned.dropLastCharacters(static_cast<int>(juce::String(suffix).length())).trim();

    if (cleaned.isEmpty())
        return fallback;

    const auto utf8 = cleaned.toRawUTF8();
    char* endPtr = nullptr;
    errno = 0;
    const double parsed = std::strtod(utf8, &endPtr);
    if (errno != 0 || endPtr == utf8 || *endPtr != '\0' || !std::isfinite(parsed))
        return fallback;

    return dsp::sanitizeRange(static_cast<float>(parsed), minVal, maxVal, fallback);
}

inline juce::String formatDbValue(float value, float minVal, float maxVal, float fallback)
{
    const float safe = dsp::sanitizeRange(value, minVal, maxVal, fallback);
    const float display = (std::abs(safe) < 0.05f) ? 0.0f : safe;
    const juce::String prefix = (display > 0.0f) ? "+" : "";
    return prefix + juce::String(display, 1) + " dB";
}

inline juce::String formatGainDb(float value, int /*maximumStringLength*/)
{
    return formatDbValue(value, dsp::kMinGainDb, dsp::kMaxGainDb, dsp::kDefaultGainDb);
}

inline float parseGainDb(const juce::String& text)
{
    return parseNumericWithSuffix(text, "db", dsp::kMinGainDb, dsp::kMaxGainDb, dsp::kDefaultGainDb);
}

inline juce::String formatPercent(float value, int /*maximumStringLength*/)
{
    const float safe = dsp::sanitizeRange(value, dsp::kMinUnit, dsp::kMaxUnit, dsp::kDefaultUnit);
    return juce::String(std::lround(safe * 100.0f)) + "%";
}

inline float parsePercent(const juce::String& text)
{
    juce::String cleaned = text.trim();
    const bool hadPercent = cleaned.endsWithChar('%');
    if (hadPercent)
        cleaned = cleaned.dropLastCharacters(1).trim();

    const float parsed = parseNumericWithSuffix(cleaned, nullptr, 0.0f, 100.0f, 0.0f);
    if (hadPercent || parsed > 1.0f)
        return dsp::sanitizeRange(parsed * 0.01f, dsp::kMinUnit, dsp::kMaxUnit, dsp::kDefaultUnit);
    return dsp::sanitizeRange(parsed, dsp::kMinUnit, dsp::kMaxUnit, dsp::kDefaultUnit);
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addDbParam = [&](const char* id, const char* name, float minDb, float maxDb, float defaultDb)
    {
        const juce::NormalisableRange<float> range(minDb, maxDb, 0.0f);
        const auto attrs = juce::AudioParameterFloatAttributes()
                               .withLabel("dB")
                               .withStringFromValueFunction([minDb, maxDb, defaultDb](float v, int)
                               {
                                   return formatDbValue(v, minDb, maxDb, defaultDb);
                               })
                               .withValueFromStringFunction([minDb, maxDb, defaultDb](const juce::String& t)
                               {
                                   return parseNumericWithSuffix(t, "db", minDb, maxDb, defaultDb);
                               });
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, 1}, name, range, defaultDb, attrs));
    };

    auto addPercentParam = [&](const char* id, const char* name)
    {
        const juce::NormalisableRange<float> range(dsp::kMinUnit, dsp::kMaxUnit, 0.0f);
        const auto attrs = juce::AudioParameterFloatAttributes()
                               .withLabel("%")
                               .withStringFromValueFunction(formatPercent)
                               .withValueFromStringFunction(parsePercent);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, 1}, name, range, dsp::kDefaultUnit, attrs));
    };

    auto addHzParam = [&](const char* id, const char* name, float minHz, float maxHz, float defaultHz, float skew, bool isLowCut = false)
    {
        juce::NormalisableRange<float> range(minHz, maxHz, 0.0f);
        range.skew = skew;
        const auto attrs = juce::AudioParameterFloatAttributes()
                               .withLabel("Hz")
                               .withStringFromValueFunction([minHz, maxHz, defaultHz, isLowCut](float v, int)
                               {
                                   const float safe = dsp::sanitizeRange(v, minHz, maxHz, defaultHz);
                                   if (isLowCut && !dsp::lowCutEnabled(safe))
                                       return juce::String("Off");
                                   return juce::String(std::lround(safe)) + " Hz";
                               })
                               .withValueFromStringFunction([minHz, maxHz, defaultHz](const juce::String& t)
                               {
                                   return parseNumericWithSuffix(t, "hz", minHz, maxHz, defaultHz);
                               });
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, 1}, name, range, defaultHz, attrs));
    };

    auto addBoolParam = [&](const char* id, const char* name, bool defaultVal)
    {
        const auto attrs = juce::AudioParameterBoolAttributes()
                               .withStringFromValueFunction([](bool v, int)
                               {
                                   return v ? juce::String("On") : juce::String("Off");
                               })
                               .withValueFromStringFunction([](const juce::String& text)
                               {
                                   const auto t = text.trim().toLowerCase();
                                   return t == "on" || t == "true" || t == "1" || t == "bypass" || t == "bypassed";
                               });
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{id, 1}, name, defaultVal, attrs));
    };

    // --- Input Scope (kept across tone presets) ---
    addDbParam(dsp::kInputTrimParamId, "Input Trim", dsp::kMinGainDb, dsp::kMaxGainDb, dsp::kDefaultGainDb);

    // --- Tone Scope (switched by tone presets) ---
    addPercentParam(dsp::kPreampDriveParamId, "Drive");
    addPercentParam(dsp::kPreampBlendParamId, "Blend");
    addPercentParam(dsp::kPreampPunchParamId, "Punch");
    addPercentParam(dsp::kPreampHarmonicsParamId, "Harmonics");
    addPercentParam(dsp::kPreampTouchParamId, "Touch");
    addHzParam(dsp::kPreampLowProtectHzParamId, "Low Protect",
               dsp::kMinLowProtectHz, dsp::kMaxLowProtectHz, dsp::kDefaultLowProtectHz, 0.7f);

    addDbParam(dsp::kEqBassDbParamId, "Bass", dsp::kMinEqDb, dsp::kMaxEqDb, dsp::kDefaultEqDb);
    addDbParam(dsp::kEqContourDbParamId, "Contour", dsp::kMinEqDb, dsp::kMaxEqDb, dsp::kDefaultEqDb);
    addDbParam(dsp::kEqTrebleDbParamId, "Treble", dsp::kMinEqDb, dsp::kMaxEqDb, dsp::kDefaultEqDb);
    addHzParam(dsp::kEqMidFreqHzParamId, "Mid Freq",
               dsp::kMinMidFreqHz, dsp::kMaxMidFreqHz, dsp::kDefaultMidFreqHz, 0.5f);

    {
        juce::NormalisableRange<float> qRange(dsp::kMinMidQ, dsp::kMaxMidQ, 0.0f);
        qRange.skew = 0.6f;
        const auto qAttrs = juce::AudioParameterFloatAttributes()
                                .withStringFromValueFunction([](float v, int)
                                {
                                    return juce::String(dsp::sanitizeRange(v, dsp::kMinMidQ, dsp::kMaxMidQ, dsp::kDefaultMidQ), 2);
                                })
                                .withValueFromStringFunction([](const juce::String& t)
                                {
                                    return parseNumericWithSuffix(t, "q", dsp::kMinMidQ, dsp::kMaxMidQ, dsp::kDefaultMidQ);
                                });
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{dsp::kEqMidQParamId, 1}, "Mid Q", qRange, dsp::kDefaultMidQ, qAttrs));
    }

    addDbParam(dsp::kPresetLevelDbParamId, "Preset Level",
               dsp::kMinPresetLevelDb, dsp::kMaxPresetLevelDb, dsp::kDefaultPresetLevelDb);

    // --- Global Venue Calibration & Master Output Scope (kept across tone presets) ---
    addBoolParam(dsp::kGlobalEqEnabledParamId, "Global EQ", dsp::kDefaultGlobalEqEnabled);
    addHzParam(dsp::kGlobalLowCutHzParamId, "Global Low Cut",
               dsp::kMinGlobalLowCutHz, dsp::kMaxGlobalLowCutHz, dsp::kDefaultGlobalLowCutHz, 0.6f, true);
    addHzParam(dsp::kGlobalEqLowFreqHzParamId, "Global Low Freq",
               dsp::kMinGlobalLowFreqHz, dsp::kMaxGlobalLowFreqHz, dsp::kDefaultGlobalLowFreqHz, 0.6f);
    addDbParam(dsp::kGlobalEqLowDbParamId, "Global Low", dsp::kMinEqDb, dsp::kMaxEqDb, dsp::kDefaultEqDb);
    addHzParam(dsp::kGlobalEqHighFreqHzParamId, "Global High Freq",
               dsp::kMinGlobalHighFreqHz, dsp::kMaxGlobalHighFreqHz, dsp::kDefaultGlobalHighFreqHz, 0.6f);
    addDbParam(dsp::kGlobalEqHighDbParamId, "Global High", dsp::kMinEqDb, dsp::kMaxEqDb, dsp::kDefaultEqDb);
    addDbParam(dsp::kOutputParamId, "Output", dsp::kMinGainDb, dsp::kMaxGainDb, dsp::kDefaultGainDb);

    // --- Instance Scope (kept across tone presets) ---
    addBoolParam(dsp::kBypassParamId, "Bypass", dsp::kDefaultBypass);

    return layout;
}

} // namespace subtria::plugin
