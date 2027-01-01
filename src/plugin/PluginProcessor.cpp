#include "plugin/PluginProcessor.h"
#include "plugin/ParameterLayout.h"
#include "plugin/PluginEditor.h"

#include <algorithm>

namespace subtria::plugin
{

SubtriaAudioProcessor::SubtriaAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, kStateRootTag, createParameterLayout())
{
    cacheParameterPointers();
    storeBaselineTone(dsp::kFactoryPresets[dsp::kInitPresetIndex].tone);
    lastCoherentParams_ = readParametersFromApvts();
}

SubtriaAudioProcessor::~SubtriaAudioProcessor() = default;

void SubtriaAudioProcessor::cacheParameterPointers() noexcept
{
    inputTrimParam_ = apvts_.getRawParameterValue(dsp::kInputTrimParamId);

    driveParam_ = apvts_.getRawParameterValue(dsp::kPreampDriveParamId);
    blendParam_ = apvts_.getRawParameterValue(dsp::kPreampBlendParamId);
    punchParam_ = apvts_.getRawParameterValue(dsp::kPreampPunchParamId);
    harmonicsParam_ = apvts_.getRawParameterValue(dsp::kPreampHarmonicsParamId);
    touchParam_ = apvts_.getRawParameterValue(dsp::kPreampTouchParamId);
    lowProtectHzParam_ = apvts_.getRawParameterValue(dsp::kPreampLowProtectHzParamId);
    bassDbParam_ = apvts_.getRawParameterValue(dsp::kEqBassDbParamId);
    contourDbParam_ = apvts_.getRawParameterValue(dsp::kEqContourDbParamId);
    trebleDbParam_ = apvts_.getRawParameterValue(dsp::kEqTrebleDbParamId);
    midFreqHzParam_ = apvts_.getRawParameterValue(dsp::kEqMidFreqHzParamId);
    midQParam_ = apvts_.getRawParameterValue(dsp::kEqMidQParamId);
    presetLevelDbParam_ = apvts_.getRawParameterValue(dsp::kPresetLevelDbParamId);

    globalEqEnabledParam_ = apvts_.getRawParameterValue(dsp::kGlobalEqEnabledParamId);
    globalLowCutHzParam_ = apvts_.getRawParameterValue(dsp::kGlobalLowCutHzParamId);
    globalLowFreqHzParam_ = apvts_.getRawParameterValue(dsp::kGlobalEqLowFreqHzParamId);
    globalLowDbParam_ = apvts_.getRawParameterValue(dsp::kGlobalEqLowDbParamId);
    globalHighFreqHzParam_ = apvts_.getRawParameterValue(dsp::kGlobalEqHighFreqHzParamId);
    globalHighDbParam_ = apvts_.getRawParameterValue(dsp::kGlobalEqHighDbParamId);
    outputParam_ = apvts_.getRawParameterValue(dsp::kOutputParamId);

    bypassRawParam_ = apvts_.getRawParameterValue(dsp::kBypassParamId);
    bypassParam_ = dynamic_cast<juce::AudioParameterBool*>(apvts_.getParameter(dsp::kBypassParamId));

    jassert(inputTrimParam_ != nullptr && outputParam_ != nullptr && bypassParam_ != nullptr);
    jassert(driveParam_ != nullptr && blendParam_ != nullptr && punchParam_ != nullptr);
    jassert(harmonicsParam_ != nullptr && touchParam_ != nullptr && lowProtectHzParam_ != nullptr);
    jassert(bassDbParam_ != nullptr && contourDbParam_ != nullptr && trebleDbParam_ != nullptr);
    jassert(midFreqHzParam_ != nullptr && midQParam_ != nullptr && presetLevelDbParam_ != nullptr);
    jassert(globalEqEnabledParam_ != nullptr && globalLowCutHzParam_ != nullptr);
    jassert(globalLowFreqHzParam_ != nullptr && globalLowDbParam_ != nullptr);
    jassert(globalHighFreqHzParam_ != nullptr && globalHighDbParam_ != nullptr);
}

void SubtriaAudioProcessor::storeBaselineTone(const dsp::ToneParameters& tone) noexcept
{
    baselineTone_[0].store(tone.drive, std::memory_order_relaxed);
    baselineTone_[1].store(tone.blend, std::memory_order_relaxed);
    baselineTone_[2].store(tone.punch, std::memory_order_relaxed);
    baselineTone_[3].store(tone.harmonics, std::memory_order_relaxed);
    baselineTone_[4].store(tone.touch, std::memory_order_relaxed);
    baselineTone_[5].store(tone.lowProtectHz, std::memory_order_relaxed);
    baselineTone_[6].store(tone.bassDb, std::memory_order_relaxed);
    baselineTone_[7].store(tone.contourDb, std::memory_order_relaxed);
    baselineTone_[8].store(tone.trebleDb, std::memory_order_relaxed);
    baselineTone_[9].store(tone.midFreqHz, std::memory_order_relaxed);
    baselineTone_[10].store(tone.midQ, std::memory_order_relaxed);
    baselineTone_[11].store(tone.presetLevelDb, std::memory_order_release);
}

dsp::ToneParameters SubtriaAudioProcessor::loadBaselineTone() const noexcept
{
    dsp::ToneParameters t{};
    t.presetLevelDb = baselineTone_[11].load(std::memory_order_acquire);
    t.drive = baselineTone_[0].load(std::memory_order_relaxed);
    t.blend = baselineTone_[1].load(std::memory_order_relaxed);
    t.punch = baselineTone_[2].load(std::memory_order_relaxed);
    t.harmonics = baselineTone_[3].load(std::memory_order_relaxed);
    t.touch = baselineTone_[4].load(std::memory_order_relaxed);
    t.lowProtectHz = baselineTone_[5].load(std::memory_order_relaxed);
    t.bassDb = baselineTone_[6].load(std::memory_order_relaxed);
    t.contourDb = baselineTone_[7].load(std::memory_order_relaxed);
    t.trebleDb = baselineTone_[8].load(std::memory_order_relaxed);
    t.midFreqHz = baselineTone_[9].load(std::memory_order_relaxed);
    t.midQ = baselineTone_[10].load(std::memory_order_relaxed);
    return t;
}

const juce::String SubtriaAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool SubtriaAudioProcessor::acceptsMidi() const { return false; }
bool SubtriaAudioProcessor::producesMidi() const { return false; }
bool SubtriaAudioProcessor::isMidiEffect() const { return false; }
double SubtriaAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int SubtriaAudioProcessor::getNumPrograms()
{
    return static_cast<int>(dsp::kFactoryPresets.size());
}

int SubtriaAudioProcessor::getCurrentProgram()
{
    const int idx = publishedPresetIndex_.load(std::memory_order_acquire);
    return (idx >= 0) ? idx : 0;
}

void SubtriaAudioProcessor::setCurrentProgram(int index)
{
    if (index >= 0 && index < static_cast<int>(dsp::kFactoryPresets.size()))
        selectFactoryPreset(index);
}

const juce::String SubtriaAudioProcessor::getProgramName(int index)
{
    return getFactoryPresetName(index);
}

void SubtriaAudioProcessor::changeProgramName(int /*index*/, const juce::String& /*newName*/)
{
}

juce::String SubtriaAudioProcessor::getFactoryPresetName(int index) const
{
    if (index >= 0 && index < static_cast<int>(dsp::kFactoryPresets.size()))
        return dsp::kFactoryPresets[static_cast<std::size_t>(index)].name;
    return {};
}

juce::String SubtriaAudioProcessor::getActivePresetName() const
{
    std::lock_guard<std::mutex> lock(metaMutex_);
    return activeMeta_.name;
}

bool SubtriaAudioProcessor::isActivePresetModified() const noexcept
{
    return !dsp::toneParametersNearEqual(readToneFromApvts(), loadBaselineTone());
}

void SubtriaAudioProcessor::applyToneBulkUpdate(const dsp::ToneParameters& newTone,
                                                const PresetMetadata& meta,
                                                int factoryIndex)
{
    std::lock_guard<std::mutex> lock(bulkWriteMutex_);
    bulkEpoch_.fetch_add(1u, std::memory_order_acq_rel);

    auto updatedState = apvts_.copyState();
    writeToneParametersToValueTree(updatedState, newTone);
    updatedState.setProperty("presetId", meta.id, nullptr);
    updatedState.setProperty("presetName", meta.name, nullptr);
    updatedState.setProperty("presetIsFactory", meta.isFactory, nullptr);
    apvts_.replaceState(updatedState);

    // Construct coherent bundle preserving current Input/Global/Instance scopes verbatim.
    dsp::Parameters coherent = readParametersFromApvts();
    dsp::applyToneParameters(coherent, newTone);
    bundleMailbox_.publish(PublishedBundle{coherent, false});

    storeBaselineTone(newTone);
    {
        std::lock_guard<std::mutex> metaLock(metaMutex_);
        activeMeta_ = meta;
    }
    publishedPresetIndex_.store(factoryIndex, std::memory_order_release);

    bulkEpoch_.fetch_add(1u, std::memory_order_release);
}

bool SubtriaAudioProcessor::selectFactoryPreset(int index)
{
    if (index < 0 || index >= static_cast<int>(dsp::kFactoryPresets.size()))
        return false;

    const auto& preset = dsp::kFactoryPresets[static_cast<std::size_t>(index)];
    applyToneBulkUpdate(preset.tone, PresetMetadata{preset.id, preset.name, true}, index);
    return true;
}

bool SubtriaAudioProcessor::applyTonePresetFromXml(const juce::String& xmlText)
{
    dsp::ToneParameters parsedTone{};
    juce::String parsedName;
    if (!deserializeTonePresetXml(xmlText, parsedTone, parsedName))
        return false;

    applyToneBulkUpdate(parsedTone, PresetMetadata{"user", parsedName, false}, -1);
    return true;
}

juce::String SubtriaAudioProcessor::exportCurrentTonePresetXml(const juce::String& name) const
{
    const juce::String finalName = name.trim().isEmpty() ? getActivePresetName() : name.trim();
    return serializeTonePresetXml(readToneFromApvts(), finalName);
}

void SubtriaAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const int channelCount = std::max(1, std::min(getTotalNumOutputChannels(), dsp::kMaxChannels));
    core_.prepare(dsp::ProcessSpec{sampleRate, samplesPerBlock, channelCount});

    // Discard any older live-handoff bundle so prepareToPlay always snapshots the latest APVTS state,
    // including single-parameter automation edits made right after selectFactoryPreset().
    PublishedBundle discarded{};
    bundleMailbox_.consumeIfUpdated(discarded);

    const std::uint64_t e1 = bulkEpoch_.load(std::memory_order_acquire);
    if ((e1 & 1u) == 0u)
    {
        const dsp::Parameters candidate = readParametersFromApvts();
        std::atomic_thread_fence(std::memory_order_acquire);
        if (bulkEpoch_.load(std::memory_order_acquire) == e1)
            lastCoherentParams_ = candidate;
    }

    core_.setParameters(lastCoherentParams_, true);

    const int latency = core_.getLatencySamples();
    setLatencySamples(latency);

    publishedSampleRate_.store(core_.getSampleRate(), std::memory_order_release);
    publishedChannelCount_.store(core_.getNumChannels(), std::memory_order_release);
    publishedLatencySamples_.store(latency, std::memory_order_release);
    audioStartedSincePrepare_.store(false, std::memory_order_release);
}

void SubtriaAudioProcessor::releaseResources()
{
    core_.reset();
}

void SubtriaAudioProcessor::reset()
{
    core_.reset();
}

bool SubtriaAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn.isDisabled() || mainOut.isDisabled())
        return false;

    if (mainIn != mainOut)
        return false;

    return mainIn == juce::AudioChannelSet::mono()
        || mainIn == juce::AudioChannelSet::stereo();
}

dsp::ToneParameters SubtriaAudioProcessor::readToneFromApvts() const noexcept
{
    dsp::ToneParameters t{};
    t.drive = driveParam_->load(std::memory_order_relaxed);
    t.blend = blendParam_->load(std::memory_order_relaxed);
    t.punch = punchParam_->load(std::memory_order_relaxed);
    t.harmonics = harmonicsParam_->load(std::memory_order_relaxed);
    t.touch = touchParam_->load(std::memory_order_relaxed);
    t.lowProtectHz = lowProtectHzParam_->load(std::memory_order_relaxed);
    t.bassDb = bassDbParam_->load(std::memory_order_relaxed);
    t.contourDb = contourDbParam_->load(std::memory_order_relaxed);
    t.trebleDb = trebleDbParam_->load(std::memory_order_relaxed);
    t.midFreqHz = midFreqHzParam_->load(std::memory_order_relaxed);
    t.midQ = midQParam_->load(std::memory_order_relaxed);
    t.presetLevelDb = presetLevelDbParam_->load(std::memory_order_relaxed);
    return t;
}

dsp::Parameters SubtriaAudioProcessor::readParametersFromApvts() const noexcept
{
    dsp::Parameters params{};
    params.input.inputTrimDb = inputTrimParam_->load(std::memory_order_relaxed);
    params.tone = readToneFromApvts();
    params.global.globalEqEnabled = globalEqEnabledParam_->load(std::memory_order_relaxed) >= 0.5f;
    params.global.globalLowCutHz = globalLowCutHzParam_->load(std::memory_order_relaxed);
    params.global.globalLowFreqHz = globalLowFreqHzParam_->load(std::memory_order_relaxed);
    params.global.globalLowDb = globalLowDbParam_->load(std::memory_order_relaxed);
    params.global.globalHighFreqHz = globalHighFreqHzParam_->load(std::memory_order_relaxed);
    params.global.globalHighDb = globalHighDbParam_->load(std::memory_order_relaxed);
    params.global.outputDb = outputParam_->load(std::memory_order_relaxed);
    params.instance.bypass = bypassRawParam_->load(std::memory_order_relaxed) >= 0.5f;
    return params;
}

dsp::Parameters SubtriaAudioProcessor::acquireAudioParameters(bool& snapOut) noexcept
{
    PublishedBundle bundle{};
    const bool hasBundle = bundleMailbox_.consumeIfUpdated(bundle);

    const std::uint64_t e1 = bulkEpoch_.load(std::memory_order_acquire);
    if ((e1 & 1u) != 0u)
    {
        if (hasBundle)
        {
            lastCoherentParams_ = bundle.params;
            snapOut = bundle.snapImmediately;
        }
        else
        {
            snapOut = false;
        }
        return lastCoherentParams_;
    }

    const dsp::Parameters candidate = readParametersFromApvts();
    std::atomic_thread_fence(std::memory_order_acquire);
    const std::uint64_t e2 = bulkEpoch_.load(std::memory_order_acquire);
    if (e1 == e2)
    {
        lastCoherentParams_ = candidate;
        snapOut = hasBundle ? bundle.snapImmediately : false;
        return lastCoherentParams_;
    }

    if (hasBundle)
    {
        lastCoherentParams_ = bundle.params;
        snapOut = bundle.snapImmediately;
        return lastCoherentParams_;
    }

    if (bundleMailbox_.consumeIfUpdated(bundle))
    {
        lastCoherentParams_ = bundle.params;
        snapOut = bundle.snapImmediately;
        return lastCoherentParams_;
    }

    snapOut = false;
    return lastCoherentParams_;
}

void SubtriaAudioProcessor::runAudioBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages,
                                          bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    midiMessages.clear();

    audioStartedSincePrepare_.store(true, std::memory_order_release);

    const int numSamples = buffer.getNumSamples();
    const int totalNumInputChannels = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int activeChannels = std::min({buffer.getNumChannels(), totalNumOutputChannels, dsp::kMaxChannels});

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    for (int ch = activeChannels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear(ch, 0, numSamples);

    bool snap = false;
    dsp::Parameters params = acquireAudioParameters(snap);
    if (forceBypass)
        params.instance.bypass = true;

    core_.setParameters(params, snap);
    core_.process(buffer.getArrayOfWritePointers(), activeChannels, numSamples);
}

void SubtriaAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    runAudioBlock(buffer, midiMessages, false);
}

void SubtriaAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    runAudioBlock(buffer, midiMessages, true);
}

bool SubtriaAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* SubtriaAudioProcessor::createEditor()
{
    return new SubtriaAudioProcessorEditor(*this);
}

void SubtriaAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    std::lock_guard<std::mutex> lock(bulkWriteMutex_);
    PresetMetadata metaCopy;
    {
        std::lock_guard<std::mutex> metaLock(metaMutex_);
        metaCopy = activeMeta_;
    }
    serializeState(apvts_, destData, metaCopy);
}

void SubtriaAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::lock_guard<std::mutex> lock(bulkWriteMutex_);
    bulkEpoch_.fetch_add(1u, std::memory_order_acq_rel);

    dsp::Parameters restoredParams{};
    PresetMetadata restoredMeta{};
    if (deserializeState(apvts_, data, sizeInBytes, &restoredParams, &restoredMeta))
    {
        const bool snapImmediately = !audioStartedSincePrepare_.load(std::memory_order_acquire);
        bundleMailbox_.publish(PublishedBundle{restoredParams, snapImmediately});

        int factoryIdx = -1;
        if (restoredMeta.isFactory)
        {
            for (std::size_t i = 0u; i < dsp::kFactoryPresets.size(); ++i)
            {
                if (restoredMeta.id == dsp::kFactoryPresets[i].id)
                {
                    factoryIdx = static_cast<int>(i);
                    break;
                }
            }
        }

        if (factoryIdx >= 0)
            storeBaselineTone(dsp::kFactoryPresets[static_cast<std::size_t>(factoryIdx)].tone);
        else
            storeBaselineTone(restoredParams.tone);

        {
            std::lock_guard<std::mutex> metaLock(metaMutex_);
            activeMeta_ = restoredMeta;
        }
        publishedPresetIndex_.store(factoryIdx, std::memory_order_release);
    }

    bulkEpoch_.fetch_add(1u, std::memory_order_release);
}

juce::AudioProcessorParameter* SubtriaAudioProcessor::getBypassParameter() const
{
    return bypassParam_;
}

} // namespace subtria::plugin

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new subtria::plugin::SubtriaAudioProcessor();
}
