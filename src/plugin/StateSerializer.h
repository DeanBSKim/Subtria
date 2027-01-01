#pragma once

#include "dsp/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace subtria::plugin
{

inline constexpr int kStateSchemaVersion = 2;
inline constexpr const char* kStateRootTag = "SubtriaState";
inline constexpr const char* kSchemaVersionProperty = "schemaVersion";

inline constexpr int kTonePresetSchemaVersion = 1;
inline constexpr const char* kTonePresetRootTag = "SubtriaTonePreset";

struct PresetMetadata
{
    juce::String id = "init";
    juce::String name = "Init";
    bool isFactory = true;
};

void serializeState(juce::AudioProcessorValueTreeState& apvts,
                    juce::MemoryBlock& destData,
                    const PresetMetadata& meta = {});

bool deserializeState(juce::AudioProcessorValueTreeState& apvts,
                      const void* data,
                      int sizeInBytes,
                      dsp::Parameters* outParams = nullptr,
                      PresetMetadata* outMeta = nullptr);

juce::String serializeTonePresetXml(const dsp::ToneParameters& tone, const juce::String& name);

// Reads ONLY ToneParameters + metadata; ignores any input/output/global/bypass fields if present.
bool deserializeTonePresetXml(const juce::String& xmlText,
                              dsp::ToneParameters& outTone,
                              juce::String& outName);

void writeToneParametersToValueTree(juce::ValueTree& state, const dsp::ToneParameters& tone);

} // namespace subtria::plugin
