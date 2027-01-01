#pragma once

#include "dsp/FactoryPresets.h"
#include "dsp/ProcessorCore.h"
#include "dsp/TripleBuffer.h"
#include "plugin/StateSerializer.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

namespace subtria::plugin
{

class SubtriaAudioProcessor final : public juce::AudioProcessor
{
public:
    SubtriaAudioProcessor();
    ~SubtriaAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Factory & tone-only preset API (switches ONLY ToneParameters; preserves Input/Global/Bypass).
    int getNumFactoryPresets() const noexcept { return static_cast<int>(dsp::kFactoryPresets.size()); }
    juce::String getFactoryPresetName(int index) const;
    bool selectFactoryPreset(int index);
    bool applyTonePresetFromXml(const juce::String& xmlText);
    juce::String exportCurrentTonePresetXml(const juce::String& name = {}) const;

    int getPublishedPresetIndex() const noexcept { return publishedPresetIndex_.load(std::memory_order_acquire); }
    juce::String getActivePresetName() const;
    bool isActivePresetModified() const noexcept;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts_; }
    float consumeInputPeakLinear(int channel) noexcept { return core_.consumeInputPeakLinear(channel); }
    float consumeOutputPeakLinear(int channel) noexcept { return core_.consumeOutputPeakLinear(channel); }

    double getPublishedSampleRate() const noexcept { return publishedSampleRate_.load(std::memory_order_acquire); }
    int getPublishedChannelCount() const noexcept { return publishedChannelCount_.load(std::memory_order_acquire); }
    int getPublishedLatencySamples() const noexcept { return publishedLatencySamples_.load(std::memory_order_acquire); }

private:
    struct PublishedBundle
    {
        dsp::Parameters params{};
        bool snapImmediately = false;
    };

    void cacheParameterPointers() noexcept;
    void storeBaselineTone(const dsp::ToneParameters& tone) noexcept;
    dsp::ToneParameters loadBaselineTone() const noexcept;
    dsp::ToneParameters readToneFromApvts() const noexcept;
    dsp::Parameters readParametersFromApvts() const noexcept;
    dsp::Parameters acquireAudioParameters(bool& snapOut) noexcept;
    void runAudioBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, bool forceBypass);
    void applyToneBulkUpdate(const dsp::ToneParameters& newTone, const PresetMetadata& meta, int factoryIndex);

    juce::AudioProcessorValueTreeState apvts_;

    // Cached atomic parameter pointers (no lookup or allocation in audio path).
    std::atomic<float>* inputTrimParam_ = nullptr;

    std::atomic<float>* driveParam_ = nullptr;
    std::atomic<float>* blendParam_ = nullptr;
    std::atomic<float>* punchParam_ = nullptr;
    std::atomic<float>* harmonicsParam_ = nullptr;
    std::atomic<float>* touchParam_ = nullptr;
    std::atomic<float>* lowProtectHzParam_ = nullptr;
    std::atomic<float>* bassDbParam_ = nullptr;
    std::atomic<float>* contourDbParam_ = nullptr;
    std::atomic<float>* trebleDbParam_ = nullptr;
    std::atomic<float>* midFreqHzParam_ = nullptr;
    std::atomic<float>* midQParam_ = nullptr;
    std::atomic<float>* presetLevelDbParam_ = nullptr;

    std::atomic<float>* globalEqEnabledParam_ = nullptr;
    std::atomic<float>* globalLowCutHzParam_ = nullptr;
    std::atomic<float>* globalLowFreqHzParam_ = nullptr;
    std::atomic<float>* globalLowDbParam_ = nullptr;
    std::atomic<float>* globalHighFreqHzParam_ = nullptr;
    std::atomic<float>* globalHighDbParam_ = nullptr;
    std::atomic<float>* outputParam_ = nullptr;

    std::atomic<float>* bypassRawParam_ = nullptr;
    juce::AudioParameterBool* bypassParam_ = nullptr;

    // Non-audio bulk writers only; never locked from the audio thread.
    std::mutex bulkWriteMutex_;
    mutable std::mutex metaMutex_;
    PresetMetadata activeMeta_{"init", "Init", true};
    std::array<std::atomic<float>, 12> baselineTone_{};
    std::atomic<int> publishedPresetIndex_{0};

    std::atomic<std::uint64_t> bulkEpoch_{0u};
    dsp::TripleBuffer<PublishedBundle> bundleMailbox_;
    dsp::Parameters lastCoherentParams_{};
    std::atomic<bool> audioStartedSincePrepare_{false};

    // Atomic UI status snapshots published by prepareToPlay().
    std::atomic<double> publishedSampleRate_{48000.0};
    std::atomic<int> publishedChannelCount_{2};
    std::atomic<int> publishedLatencySamples_{0};

    dsp::ProcessorCore core_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SubtriaAudioProcessor)
};

} // namespace subtria::plugin
