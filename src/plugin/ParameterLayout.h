#pragma once

#include "dsp/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>

namespace subtria::plugin
{

inline juce::String formatGainDb(float value, int /*maximumStringLength*/)
{
    const float safe = dsp::sanitizeGainDb(value);
    const float display = (std::abs(safe) < 0.05f) ? 0.0f : safe;
    const juce::String prefix = (display > 0.0f) ? "+" : "";
    return prefix + juce::String(display, 1) + " dB";
}

inline float parseGainDb(const juce::String& text)
{
    juce::String cleaned = text.trim();
    if (cleaned.endsWithIgnoreCase("db"))
        cleaned = cleaned.dropLastCharacters(2).trim();

    if (cleaned.isEmpty())
        return dsp::kDefaultGainDb;

    const auto utf8 = cleaned.toRawUTF8();
    char* endPtr = nullptr;
    const double parsed = std::strtod(utf8, &endPtr);
    if (endPtr == utf8 || *endPtr != '\0' || !std::isfinite(parsed))
        return dsp::kDefaultGainDb;

    return dsp::sanitizeGainDb(static_cast<float>(parsed));
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const juce::NormalisableRange<float> gainRange(dsp::kMinGainDb, dsp::kMaxGainDb, 0.0f);
    const auto gainAttrs = juce::AudioParameterFloatAttributes()
                               .withLabel("dB")
                               .withStringFromValueFunction(formatGainDb)
                               .withValueFromStringFunction(parseGainDb);

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{dsp::kInputTrimParamId, 1},
        "Input Trim",
        gainRange,
        dsp::kDefaultGainDb,
        gainAttrs));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{dsp::kOutputParamId, 1},
        "Output",
        gainRange,
        dsp::kDefaultGainDb,
        gainAttrs));

    const auto bypassAttrs = juce::AudioParameterBoolAttributes()
                                 .withStringFromValueFunction([](bool v, int) { return v ? juce::String("On") : juce::String("Off"); })
                                 .withValueFromStringFunction([](const juce::String& text)
                                 {
                                     const auto t = text.trim().toLowerCase();
                                     return t == "on" || t == "true" || t == "1" || t == "bypass" || t == "bypassed";
                                 });

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{dsp::kBypassParamId, 1},
        "Bypass",
        dsp::kDefaultBypass,
        bypassAttrs));

    return layout;
}

} // namespace subtria::plugin
