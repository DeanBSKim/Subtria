#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace subtria::plugin
{

inline constexpr int kStateSchemaVersion = 1;
inline constexpr const char* kStateRootTag = "SubtriaState";
inline constexpr const char* kSchemaVersionProperty = "schemaVersion";

void serializeState(juce::AudioProcessorValueTreeState& apvts, juce::MemoryBlock& destData);
bool deserializeState(juce::AudioProcessorValueTreeState& apvts, const void* data, int sizeInBytes);

} // namespace subtria::plugin
