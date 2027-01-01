#include "plugin/PluginProcessor.h"
#include "plugin/ParameterLayout.h"
#include "plugin/PluginEditor.h"
#include "plugin/StateSerializer.h"

#include <algorithm>

namespace subtria::plugin
{

SubtriaAudioProcessor::SubtriaAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, kStateRootTag, createParameterLayout())
{
    inputTrimParam_ = apvts_.getRawParameterValue(dsp::kInputTrimParamId);
    outputParam_ = apvts_.getRawParameterValue(dsp::kOutputParamId);
    bypassRawParam_ = apvts_.getRawParameterValue(dsp::kBypassParamId);
    bypassParam_ = dynamic_cast<juce::AudioParameterBool*>(apvts_.getParameter(dsp::kBypassParamId));

    jassert(inputTrimParam_ != nullptr);
    jassert(outputParam_ != nullptr);
    jassert(bypassRawParam_ != nullptr);
    jassert(bypassParam_ != nullptr);

    lastCoherentParams_ = readParametersFromApvts();
}

SubtriaAudioProcessor::~SubtriaAudioProcessor() = default;

const juce::String SubtriaAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool SubtriaAudioProcessor::acceptsMidi() const
{
    return false;
}

bool SubtriaAudioProcessor::producesMidi() const
{
    return false;
}

bool SubtriaAudioProcessor::isMidiEffect() const
{
    return false;
}

double SubtriaAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int SubtriaAudioProcessor::getNumPrograms()
{
    return 1;
}

int SubtriaAudioProcessor::getCurrentProgram()
{
    return 0;
}

void SubtriaAudioProcessor::setCurrentProgram(int /*index*/)
{
}

const juce::String SubtriaAudioProcessor::getProgramName(int /*index*/)
{
    return "Default";
}

void SubtriaAudioProcessor::changeProgramName(int /*index*/, const juce::String& /*newName*/)
{
}

void SubtriaAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const int channelCount = std::max(1, std::min(getTotalNumOutputChannels(), dsp::kMaxChannels));
    core_.prepare(dsp::ProcessSpec{sampleRate, samplesPerBlock, channelCount});

    bool ignoredSnap = false;
    const dsp::Parameters initialParams = acquireAudioParameters(ignoredSnap);
    lastCoherentParams_ = initialParams;
    core_.setParameters(initialParams, true);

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

dsp::Parameters SubtriaAudioProcessor::readParametersFromApvts() const noexcept
{
    dsp::Parameters params{};
    if (inputTrimParam_ != nullptr)
        params.inputTrimDb = inputTrimParam_->load(std::memory_order_relaxed);
    if (outputParam_ != nullptr)
        params.outputDb = outputParam_->load(std::memory_order_relaxed);
    if (bypassRawParam_ != nullptr)
        params.bypass = bypassRawParam_->load(std::memory_order_relaxed) >= 0.5f;
    return params;
}

dsp::Parameters SubtriaAudioProcessor::acquireAudioParameters(bool& snapOut) noexcept
{
    PublishedBundle bundle{};
    if (bundleMailbox_.consumeIfUpdated(bundle))
    {
        lastCoherentParams_ = bundle.params;
        snapOut = bundle.snapImmediately;
        return lastCoherentParams_;
    }

    const std::uint64_t e1 = bulkEpoch_.load(std::memory_order_acquire);
    if ((e1 & 1u) != 0u)
    {
        snapOut = false;
        return lastCoherentParams_;
    }

    const dsp::Parameters candidate = readParametersFromApvts();
    std::atomic_thread_fence(std::memory_order_acquire);
    const std::uint64_t e2 = bulkEpoch_.load(std::memory_order_acquire);
    if (e1 == e2)
    {
        lastCoherentParams_ = candidate;
        snapOut = false;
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
        params.bypass = true;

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

bool SubtriaAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* SubtriaAudioProcessor::createEditor()
{
    return new SubtriaAudioProcessorEditor(*this);
}

void SubtriaAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    std::lock_guard<std::mutex> lock(bulkWriteMutex_);
    serializeState(apvts_, destData);
}

void SubtriaAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::lock_guard<std::mutex> lock(bulkWriteMutex_);
    bulkEpoch_.fetch_add(1u, std::memory_order_acq_rel);

    dsp::Parameters restoredParams{};
    if (deserializeState(apvts_, data, sizeInBytes, &restoredParams))
    {
        const bool snapImmediately = !audioStartedSincePrepare_.load(std::memory_order_acquire);
        bundleMailbox_.publish(PublishedBundle{restoredParams, snapImmediately});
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
