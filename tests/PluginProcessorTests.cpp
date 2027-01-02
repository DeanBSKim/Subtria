#include "TestHelpers.h"
#include "dsp/FactoryPresets.h"
#include "dsp/Parameters.h"
#include "plugin/ParameterLayout.h"
#include "plugin/PluginProcessor.h"
#include "plugin/StateSerializer.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

namespace
{

using subtria::plugin::SubtriaAudioProcessor;
using subtria::plugin::formatGainDb;
using subtria::plugin::kStateRootTag;
using subtria::plugin::kTonePresetRootTag;
using subtria::test::TestContext;
using subtria::test::allFinite;
using subtria::test::dbToLinDouble;
using subtria::test::makeSine;
using subtria::test::maxAbsDiff;
using subtria::test::peakDb;

constexpr std::array<double, 3> kSampleRates{44100.0, 48000.0, 96000.0};
constexpr std::array<int, 7> kBlockSizes{1, 31, 32, 33, 64, 127, 512};

juce::AudioProcessor::BusesLayout makeLayout(const juce::AudioChannelSet& inSet,
                                             const juce::AudioChannelSet& outSet)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(inSet);
    layout.outputBuses.add(outSet);
    return layout;
}

void setParamNormalized(juce::AudioProcessorValueTreeState& apvts, const char* id, float plainValue)
{
    auto* param = apvts.getParameter(id);
    if (param != nullptr)
        param->setValueNotifyingHost(param->convertTo0to1(plainValue));
}

float getParamPlain(juce::AudioProcessorValueTreeState& apvts, const char* id)
{
    auto* param = apvts.getParameter(id);
    if (param == nullptr)
        return std::numeric_limits<float>::quiet_NaN();
    return param->convertFrom0to1(param->getValue());
}

void processBufferInBlocks(SubtriaAudioProcessor& proc,
                           std::vector<std::vector<float>>& channels,
                           int blockSize,
                           bool callBypassed = false)
{
    const int numChannels = static_cast<int>(channels.size());
    const int totalSamples = static_cast<int>(channels[0].size());
    juce::AudioBuffer<float> block(numChannels, blockSize);
    juce::MidiBuffer midi;

    int offset = 0;
    while (offset < totalSamples)
    {
        const int n = std::min(blockSize, totalSamples - offset);
        block.setSize(numChannels, n, false, false, true);
        for (int ch = 0; ch < numChannels; ++ch)
            block.copyFrom(ch, 0, channels[static_cast<std::size_t>(ch)].data() + offset, n);

        midi.clear();
        if (callBypassed)
            proc.processBlockBypassed(block, midi);
        else
            proc.processBlock(block, midi);

        for (int ch = 0; ch < numChannels; ++ch)
            std::copy_n(block.getReadPointer(ch), n, channels[static_cast<std::size_t>(ch)].data() + offset);

        offset += n;
    }
}

void processBufferVariableBlocks(SubtriaAudioProcessor& proc,
                                   std::vector<std::vector<float>>& channels,
                                   const std::vector<int>& pattern)
{
    const int numChannels = static_cast<int>(channels.size());
    const int totalSamples = static_cast<int>(channels[0].size());
    juce::AudioBuffer<float> block(numChannels, 512);
    juce::MidiBuffer midi;

    int offset = 0;
    std::size_t idx = 0u;
    while (offset < totalSamples)
    {
        const int n = std::min(pattern[idx % pattern.size()], totalSamples - offset);
        ++idx;
        block.setSize(numChannels, n, false, false, true);
        for (int ch = 0; ch < numChannels; ++ch)
            block.copyFrom(ch, 0, channels[static_cast<std::size_t>(ch)].data() + offset, n);

        midi.clear();
        proc.processBlock(block, midi);

        for (int ch = 0; ch < numChannels; ++ch)
            std::copy_n(block.getReadPointer(ch), n, channels[static_cast<std::size_t>(ch)].data() + offset);

        offset += n;
    }
}

juce::MemoryBlock makeV1Blob(const char* versionStr,
                             const char* trimStr,
                             const char* outStr,
                             const char* bypassStr)
{
    juce::XmlElement root(kStateRootTag);
    if (versionStr != nullptr)
        root.setAttribute("schemaVersion", versionStr);
    if (trimStr != nullptr)
    {
        auto* e = root.createNewChildElement("PARAM");
        e->setAttribute("id", subtria::dsp::kInputTrimParamId);
        e->setAttribute("value", trimStr);
    }
    if (outStr != nullptr)
    {
        auto* e = root.createNewChildElement("PARAM");
        e->setAttribute("id", subtria::dsp::kOutputParamId);
        e->setAttribute("value", outStr);
    }
    if (bypassStr != nullptr)
    {
        auto* e = root.createNewChildElement("PARAM");
        e->setAttribute("id", subtria::dsp::kBypassParamId);
        e->setAttribute("value", bypassStr);
    }
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(root, blob);
    return blob;
}

void test_plugin_metadata_and_bypass_parameter(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    SUBTRIA_EXPECT(ctx, proc.getName() == "Subtria");
    SUBTRIA_EXPECT(ctx, !proc.acceptsMidi());
    SUBTRIA_EXPECT(ctx, !proc.producesMidi());
    SUBTRIA_EXPECT(ctx, !proc.isMidiEffect());
    SUBTRIA_EXPECT(ctx, proc.hasEditor());
    SUBTRIA_EXPECT(ctx, proc.getLatencySamples() == 0);

    auto* bypassParam = proc.getBypassParameter();
    SUBTRIA_EXPECT(ctx, bypassParam != nullptr);
    auto* apvtsBypass = proc.getValueTreeState().getParameter(subtria::dsp::kBypassParamId);
    SUBTRIA_EXPECT(ctx, bypassParam == apvtsBypass);
    SUBTRIA_EXPECT(ctx, proc.getParameters().size() == 21);
    auto* hpf = proc.getValueTreeState().getParameter(subtria::dsp::kGlobalLowCutHzParamId);
    SUBTRIA_EXPECT(ctx, hpf != nullptr);
    if (hpf != nullptr)
    {
        SUBTRIA_EXPECT(ctx, hpf->getText(0.0f, 32) == "Off");
        SUBTRIA_EXPECT(ctx, hpf->getText(hpf->convertTo0to1(35.0f), 32) == "35 Hz");
        SUBTRIA_EXPECT_NEAR(ctx, hpf->getValueForText("Off"), 0.0f, 1.0e-6f);
    }
    SUBTRIA_EXPECT(ctx, proc.getNumFactoryPresets() == 2);
    SUBTRIA_EXPECT(ctx, proc.getFactoryPresetName(0) == "Init");
    SUBTRIA_EXPECT(ctx, proc.getFactoryPresetName(1) == "Silk");
}

void test_plugin_supported_and_rejected_bus_layouts(TestContext& ctx)
{
    SubtriaAudioProcessor proc;

    SUBTRIA_EXPECT(ctx, proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
    SUBTRIA_EXPECT(ctx, proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));

    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::disabled(), juce::AudioChannelSet::disabled())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::createLCR(), juce::AudioChannelSet::createLCR())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::quadraphonic(), juce::AudioChannelSet::quadraphonic())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::create5point1())));
    SUBTRIA_EXPECT(ctx, !proc.isBusesLayoutSupported(makeLayout(juce::AudioChannelSet::create7point1(), juce::AudioChannelSet::create7point1())));
}

void test_plugin_default_path_and_gain_processing(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    for (bool isStereo : {false, true})
    {
        const auto chSet = isStereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
        const int chCount = isStereo ? 2 : 1;

        SubtriaAudioProcessor proc;
        SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(chSet, chSet)));
        proc.prepareToPlay(sr, 512);
        SUBTRIA_EXPECT(ctx, proc.getLatencySamples() == 0);

        std::vector<std::vector<float>> ref(static_cast<std::size_t>(chCount), makeSine(4800u, sr, 82.41, minus18));
        auto io = ref;
        processBufferInBlocks(proc, io, 128);
        for (int ch = 0; ch < chCount; ++ch)
            SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[static_cast<std::size_t>(ch)], io[static_cast<std::size_t>(ch)]) <= 1.0e-6f);

        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 6.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -3.0f);
        const std::size_t len = static_cast<std::size_t>(sr * 0.25);
        std::vector<std::vector<float>> gainIo(static_cast<std::size_t>(chCount), makeSine(len, sr, 1000.0, minus18));
        processBufferInBlocks(proc, gainIo, 64);

        const std::size_t settle = static_cast<std::size_t>(sr * 0.05);
        for (int ch = 0; ch < chCount; ++ch)
        {
            const float measured = peakDb(gainIo[static_cast<std::size_t>(ch)], settle, len);
            SUBTRIA_EXPECT_NEAR(ctx, measured, -15.0f, 0.1f);
            if (isStereo && ch == 0)
                std::cout << std::fixed << std::setprecision(4)
                          << "  plugin_stereo_gain_peak_dbfs=" << measured << "\n";
        }
    }
}

void test_plugin_bypass_and_processBlockBypassed(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    std::vector<std::vector<float>> ref{
        makeSine(4800u, sr, 55.0, minus18),
        makeSine(4800u, sr, 220.0, minus18)
    };

    {
        SubtriaAudioProcessor proc;
        SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        proc.selectFactoryPreset(1); // Silk active beneath bypass
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 24.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, 24.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);
        proc.prepareToPlay(sr, 512);

        auto io = ref;
        processBufferInBlocks(proc, io, 64, false);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
            SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[ch], io[ch]) <= 1.0e-6f);
    }

    {
        SubtriaAudioProcessor proc;
        SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        proc.selectFactoryPreset(1);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 24.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, 24.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, 0.0f);
        proc.prepareToPlay(sr, 512);

        auto io = ref;
        processBufferInBlocks(proc, io, 64, true);
        const std::size_t settle = static_cast<std::size_t>(sr * 0.015);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
        {
            float tailErr = 0.0f;
            for (std::size_t i = settle; i < io[ch].size(); ++i)
                tailErr = std::max(tailErr, std::abs(io[ch][i] - ref[ch][i]));
            SUBTRIA_EXPECT(ctx, tailErr <= 1.0e-6f);
        }
    }
}

void test_plugin_state_save_restore_roundtrip(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    juce::MemoryBlock stateBlob;

    {
        SubtriaAudioProcessor source;
        source.selectFactoryPreset(1); // Silk
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kInputTrimParamId, 7.5f);
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kOutputParamId, -4.25f);
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kEqContourDbParamId, -3.5f);
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId, 1.0f);
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId, -3.0f);
        setParamNormalized(source.getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);

        auto* trimParam = source.getValueTreeState().getParameter(subtria::dsp::kInputTrimParamId);
        auto* bypassParam = source.getBypassParameter();
        SUBTRIA_EXPECT(ctx, trimParam->getCurrentValueAsText() == formatGainDb(7.5f, 32));
        SUBTRIA_EXPECT(ctx, bypassParam->getCurrentValueAsText() == "On");
        SUBTRIA_EXPECT(ctx, source.isActivePresetModified());

        source.getStateInformation(stateBlob);
        SUBTRIA_EXPECT(ctx, stateBlob.getSize() > 0u);
    }

    {
        SubtriaAudioProcessor restored;
        SUBTRIA_EXPECT(ctx, restored.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        restored.prepareToPlay(sr, 512);
        restored.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));

        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kInputTrimParamId), 7.5f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kOutputParamId), -4.25f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kEqContourDbParamId), -3.5f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId), 1.0f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId), -3.0f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kBypassParamId), 1.0f, 1.0e-4f);
        SUBTRIA_EXPECT(ctx, restored.getPublishedPresetIndex() == 1);
        SUBTRIA_EXPECT(ctx, restored.isActivePresetModified());

        std::vector<std::vector<float>> ref{
            makeSine(2400u, sr, 220.0, minus18),
            makeSine(2400u, sr, 220.0, minus18)
        };
        auto bypassedIo = ref;
        processBufferInBlocks(restored, bypassedIo, 128);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
            SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[ch], bypassedIo[ch]) <= 1.0e-6f);

        setParamNormalized(restored.getValueTreeState(), subtria::dsp::kInputTrimParamId, -12.0f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(restored.getValueTreeState(), subtria::dsp::kInputTrimParamId), -12.0f, 1.0e-4f);
    }
}

void test_plugin_state_corrupted_and_invalid_inputs(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    SubtriaAudioProcessor proc;
    SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 3.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -12.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);
    proc.prepareToPlay(sr, 256);

    auto assertPreserved = [&]()
    {
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId), 3.0f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kOutputParamId), -12.0f, 1.0e-4f);
        SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kBypassParamId), 1.0f, 1.0e-4f);

        std::vector<std::vector<float>> ref{
            makeSine(512u, sr, 220.0, minus18),
            makeSine(512u, sr, 220.0, minus18)
        };
        auto io = ref;
        processBufferInBlocks(proc, io, 128);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[1], io[1]) <= 1.0e-6f);
    };

    auto injectBlob = [&](const juce::MemoryBlock& blob)
    {
        proc.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        assertPreserved();
    };

    proc.setStateInformation(nullptr, 0);
    assertPreserved();
    proc.setStateInformation(nullptr, 16);
    assertPreserved();

    const char garbage[] = "not-valid-xml-binary-blob";
    proc.setStateInformation(garbage, static_cast<int>(sizeof(garbage)));
    assertPreserved();

    {
        juce::XmlElement wrong("WrongState");
        juce::MemoryBlock blob;
        juce::AudioProcessor::copyXmlToBinary(wrong, blob);
        injectBlob(blob);
    }

    injectBlob(makeV1Blob(nullptr, "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("0", "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("3", "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("99", "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("abc", "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("1.5", "0.0", "0.0", "0.0"));
    injectBlob(makeV1Blob("1", "NaN", "0.0", "0.0"));
    injectBlob(makeV1Blob("1", "Inf", "0.0", "0.0"));
    injectBlob(makeV1Blob("1", "0.0", "999.0", "0.0"));
    injectBlob(makeV1Blob("1", "0.0", "-25.0", "0.0"));
    injectBlob(makeV1Blob("1", "0.0", "0.0", "2.0"));
    injectBlob(makeV1Blob("1", "0.0", "0.0", nullptr));
    injectBlob(makeV1Blob("1", "0.0", nullptr, "0.0"));
    injectBlob(makeV1Blob("1", nullptr, "0.0", "0.0"));
    injectBlob(makeV1Blob("99", "NaN", "999.0", nullptr));

    // Corrupted v2 blob (missing tone params) must also be rejected completely.
    injectBlob(makeV1Blob("2", "0.0", "0.0", "0.0"));
}

void test_plugin_valid_v1_state_restores_from_sample_zero(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    const auto v1Blob = makeV1Blob("1", "3.0", "-12.0", "0.0");

    SubtriaAudioProcessor proc;
    SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
    proc.prepareToPlay(sr, 256);
    proc.setStateInformation(v1Blob.getData(), static_cast<int>(v1Blob.getSize()));

    std::vector<std::vector<float>> io(2u, std::vector<float>(256u, minus18));
    processBufferInBlocks(proc, io, 256);
    const float expectedSample = dbToLinDouble(-27.0);
    SUBTRIA_EXPECT_NEAR(ctx, io[0][0], expectedSample, 1.0e-5f);
    SUBTRIA_EXPECT_NEAR(ctx, io[1][0], expectedSample, 1.0e-5f);
}

void test_plugin_realtime_state_switch_no_tearing_or_spike(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    const auto blobA = makeV1Blob("1", "12.0", "-12.0", "0.0");
    const auto blobB = makeV1Blob("1", "-12.0", "12.0", "0.0");

    SubtriaAudioProcessor proc;
    SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
    proc.prepareToPlay(sr, 256);
    proc.setStateInformation(blobA.getData(), static_cast<int>(blobA.getSize()));

    float worstErr = 0.0f;
    for (int i = 0; i < 20; ++i)
    {
        std::vector<std::vector<float>> io(2u, std::vector<float>(256u, minus18));
        processBufferInBlocks(proc, io, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (float s : io[static_cast<std::size_t>(ch)])
                worstErr = std::max(worstErr, std::abs(s - minus18));

        const auto& next = (i % 2 == 0) ? blobB : blobA;
        proc.setStateInformation(next.getData(), static_cast<int>(next.getSize()));
    }

    std::atomic<bool> stop{false};
    std::thread writer([&]()
    {
        int count = 0;
        while (!stop.load(std::memory_order_relaxed))
        {
            const auto& blob = (count++ % 2 == 0) ? blobB : blobA;
            proc.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        }
    });

    juce::AudioBuffer<float> block(2, 128);
    juce::MidiBuffer midi;
    for (int i = 0; i < 200; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 128; ++n)
                block.setSample(ch, n, minus18);

        midi.clear();
        proc.processBlock(block, midi);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float* data = block.getReadPointer(ch);
            for (int n = 0; n < 128; ++n)
            {
                SUBTRIA_EXPECT(ctx, std::isfinite(data[n]));
                worstErr = std::max(worstErr, std::abs(data[n] - minus18));
            }
        }
    }

    stop.store(true, std::memory_order_relaxed);
    writer.join();

    SUBTRIA_EXPECT(ctx, worstErr <= 1.0e-5f);
    std::cout << std::scientific << std::setprecision(3)
              << "  concurrent_switch_max_err=" << worstErr << std::defaultfloat << "\n";
}

void test_plugin_concurrent_prepare_and_ui_status_reads(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    std::atomic<bool> stop{false};
    std::atomic<bool> badRead{false};

    std::thread uiReader([&]()
    {
        while (!stop.load(std::memory_order_relaxed))
        {
            const double sr = proc.getPublishedSampleRate();
            const int ch = proc.getPublishedChannelCount();
            const int lat = proc.getPublishedLatencySamples();
            const int presetIdx = proc.getPublishedPresetIndex();
            const float inPeak = proc.consumeInputPeakLinear(0);
            const float outPeak = proc.consumeOutputPeakLinear(0);

            if (!(std::isfinite(sr) && sr >= 44100.0 && sr <= 96000.0)
                || (ch != 1 && ch != 2)
                || lat < 0
                || presetIdx < -1 || presetIdx >= proc.getNumFactoryPresets()
                || !std::isfinite(inPeak)
                || !std::isfinite(outPeak))
            {
                badRead.store(true, std::memory_order_relaxed);
            }
        }
    });

    for (int i = 0; i < 60; ++i)
    {
        const bool stereo = (i % 2 == 0);
        const double sr = kSampleRates[static_cast<std::size_t>(i % 3)];
        const auto chSet = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
        proc.setBusesLayout(makeLayout(chSet, chSet));
        proc.prepareToPlay(sr, 256);

        juce::AudioBuffer<float> buf(stereo ? 2 : 1, 64);
        buf.clear();
        juce::MidiBuffer midi;
        proc.processBlock(buf, midi);
    }

    stop.store(true, std::memory_order_relaxed);
    uiReader.join();

    SUBTRIA_EXPECT(ctx, !badRead.load(std::memory_order_relaxed));
}

void test_plugin_multiple_instances_isolated(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    std::unique_ptr<juce::AudioProcessor> rawA(createPluginFilter());
    std::unique_ptr<juce::AudioProcessor> rawB(createPluginFilter());
    auto* procA = dynamic_cast<SubtriaAudioProcessor*>(rawA.get());
    auto* procB = dynamic_cast<SubtriaAudioProcessor*>(rawB.get());
    SUBTRIA_EXPECT(ctx, procA != nullptr && procB != nullptr);
    if (procA == nullptr || procB == nullptr)
        return;

    setParamNormalized(procA->getValueTreeState(), subtria::dsp::kInputTrimParamId, 6.0f);
    setParamNormalized(procA->getValueTreeState(), subtria::dsp::kOutputParamId, 0.0f);
    setParamNormalized(procA->getValueTreeState(), subtria::dsp::kBypassParamId, 0.0f);

    procB->selectFactoryPreset(1); // Silk on B does not leak to A
    setParamNormalized(procB->getValueTreeState(), subtria::dsp::kInputTrimParamId, -6.0f);
    setParamNormalized(procB->getValueTreeState(), subtria::dsp::kOutputParamId, 0.0f);
    setParamNormalized(procB->getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);

    procA->prepareToPlay(sr, 256);
    procB->prepareToPlay(sr, 256);

    const std::size_t len = 2048u;
    const std::vector<float> source = makeSine(len, sr, 440.0, minus18);
    std::vector<std::vector<float>> bufA{source, source};
    std::vector<std::vector<float>> bufB{source, source};

    juce::AudioBuffer<float> blockA(2, 128);
    juce::AudioBuffer<float> blockB(2, 128);
    juce::MidiBuffer midi;
    for (int offset = 0; offset < static_cast<int>(len); offset += 128)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            blockA.copyFrom(ch, 0, bufA[static_cast<std::size_t>(ch)].data() + offset, 128);
            blockB.copyFrom(ch, 0, bufB[static_cast<std::size_t>(ch)].data() + offset, 128);
        }
        procA->processBlock(blockA, midi);
        procB->processBlock(blockB, midi);
        for (int ch = 0; ch < 2; ++ch)
        {
            std::copy_n(blockA.getReadPointer(ch), 128, bufA[static_cast<std::size_t>(ch)].data() + offset);
            std::copy_n(blockB.getReadPointer(ch), 128, bufB[static_cast<std::size_t>(ch)].data() + offset);
        }
    }

    SUBTRIA_EXPECT_NEAR(ctx, peakDb(bufA[0], 0u, len), -12.0f, 0.1f);
    SUBTRIA_EXPECT(ctx, maxAbsDiff(source, bufB[0]) <= 1.0e-6f);
}

void test_plugin_variable_blocks_and_sample_rate_switches(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    const std::vector<int> variablePattern{1, 31, 32, 33, 64, 127, 512, 13};
    float worstDiff = 0.0f;

    for (double sr : kSampleRates)
    {
        const std::vector<std::vector<float>> source{
            makeSine(1536u, sr, 82.41, minus18),
            makeSine(1536u, sr, 330.0, minus18)
        };

        SubtriaAudioProcessor refProc;
        setParamNormalized(refProc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 4.0f);
        setParamNormalized(refProc.getValueTreeState(), subtria::dsp::kOutputParamId, -2.0f);
        refProc.prepareToPlay(sr, 1536);
        auto refOut = source;
        processBufferInBlocks(refProc, refOut, 1536);

        for (int bs : kBlockSizes)
        {
            SubtriaAudioProcessor proc;
            setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 4.0f);
            setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -2.0f);
            proc.prepareToPlay(sr, bs);
            auto out = source;
            processBufferInBlocks(proc, out, bs);
            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float d = maxAbsDiff(refOut[ch], out[ch]);
                worstDiff = std::max(worstDiff, d);
                SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
            }
        }

        SubtriaAudioProcessor dynProc;
        setParamNormalized(dynProc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 4.0f);
        setParamNormalized(dynProc.getValueTreeState(), subtria::dsp::kOutputParamId, -2.0f);
        dynProc.prepareToPlay(sr, 512);
        auto dynOut = source;
        processBufferVariableBlocks(dynProc, dynOut, variablePattern);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
        {
            const float d = maxAbsDiff(refOut[ch], dynOut[ch]);
            worstDiff = std::max(worstDiff, d);
            SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
        }

        dynProc.releaseResources();
        dynProc.prepareToPlay(sr, 128);
        std::vector<std::vector<float>> dirty(2u, std::vector<float>(128u, 0.0f));
        dirty[0][0] = std::numeric_limits<float>::quiet_NaN();
        dirty[1][1] = std::numeric_limits<float>::infinity();
        processBufferInBlocks(dynProc, dirty, 64);
        SUBTRIA_EXPECT(ctx, allFinite(dirty[0]) && allFinite(dirty[1]));

        auto recovered = source;
        processBufferVariableBlocks(dynProc, recovered, variablePattern);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
            SUBTRIA_EXPECT(ctx, maxAbsDiff(refOut[ch], recovered[ch]) <= 1.0e-6f);
    }

    std::cout << "  plugin_worst_block_diff=" << worstDiff << "\n";
}

// ============================================================================
// Stage 2A State Separation & Preset Tests (4)
// ============================================================================

void test_plugin_v1_state_migration_preserves_neutral_sound(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    const auto v1Blob = makeV1Blob("1", "3.0", "-12.0", "0.0");

    SubtriaAudioProcessor proc;
    // Start dirty (Silk + Global EQ On) to confirm v1 migration resets new stages neutrally.
    proc.selectFactoryPreset(1);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId, 1.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId, -6.0f);
    proc.prepareToPlay(sr, 256);

    proc.setStateInformation(v1Blob.getData(), static_cast<int>(v1Blob.getSize()));

    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId), 3.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kOutputParamId), -12.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampDriveParamId), 0.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampBlendParamId), 0.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPresetLevelDbParamId), 0.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId), 0.0f, 1.0e-4f);
    SUBTRIA_EXPECT(ctx, proc.getPublishedPresetIndex() == 0);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    // Re-saved state must carry schemaVersion=2.
    juce::MemoryBlock resaved;
    proc.getStateInformation(resaved);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(resaved.getData(), static_cast<int>(resaved.getSize()));
    SUBTRIA_EXPECT(ctx, xml != nullptr && xml->getIntAttribute("schemaVersion", 0) == 2);

    // Output must match pure -9 dB gain (neutral Tone + Global EQ Off).
    std::vector<std::vector<float>> io(2u, std::vector<float>(256u, minus18));
    processBufferInBlocks(proc, io, 256);
    SUBTRIA_EXPECT_NEAR(ctx, io[0][0], dbToLinDouble(-27.0), 1.0e-5f);
}

void test_plugin_preset_switch_preserves_input_global_and_bypass(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    for (bool bypassed : {false, true})
    {
        SubtriaAudioProcessor proc;
        SUBTRIA_EXPECT(ctx, proc.setBusesLayout(makeLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 3.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -6.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId, 1.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowFreqHzParamId, 120.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId, -3.0f);
        setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, bypassed ? 1.0f : 0.0f);
        proc.prepareToPlay(sr, 256);

        for (int idx : {1, 0, 1, 0})
        {
            SUBTRIA_EXPECT(ctx, proc.selectFactoryPreset(idx));
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId), 3.0f, 1.0e-4f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kOutputParamId), -6.0f, 1.0e-4f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId), 1.0f, 1.0e-4f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowFreqHzParamId), 120.0f, 1.0e-2f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId), -3.0f, 1.0e-4f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kBypassParamId), bypassed ? 1.0f : 0.0f, 1.0e-4f);

            const auto& expectedTone = subtria::dsp::kFactoryPresets[static_cast<std::size_t>(idx)].tone;
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampDriveParamId), expectedTone.drive, 1.0e-4f);
            SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampBlendParamId), expectedTone.blend, 1.0e-4f);

            if (bypassed)
            {
                std::vector<std::vector<float>> ref{
                    makeSine(512u, sr, 82.41, minus18),
                    makeSine(512u, sr, 220.0, minus18)
                };
                auto io = ref;
                processBufferInBlocks(proc, io, 128);
                SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
                SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[1], io[1]) <= 1.0e-6f);
            }
        }
    }
}

void test_plugin_tone_preset_xml_isolation_and_failure_recovery(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, -3.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -12.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId, 0.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId, -4.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);

    // Export Silk tone preset, then inject hostile Input/Global/Output/Bypass fields into the XML.
    auto silkXmlStr = subtria::plugin::serializeTonePresetXml(
        subtria::dsp::kFactoryPresets[subtria::dsp::kSilkPresetIndex].tone, "My Finger");
    auto parsed = juce::XmlDocument::parse(silkXmlStr);
    SUBTRIA_EXPECT(ctx, parsed != nullptr);
    if (parsed == nullptr)
        return;

    auto addHostile = [&](const char* id, const char* value)
    {
        auto* e = parsed->createNewChildElement("PARAM");
        e->setAttribute("id", id);
        e->setAttribute("value", value);
    };
    addHostile(subtria::dsp::kInputTrimParamId, "24.0");
    addHostile(subtria::dsp::kOutputParamId, "24.0");
    addHostile(subtria::dsp::kGlobalEqEnabledParamId, "1.0");
    addHostile(subtria::dsp::kGlobalEqLowDbParamId, "12.0");
    addHostile(subtria::dsp::kBypassParamId, "0.0");

    // Must apply Silk Tone ONLY and ignore all hostile non-tone fields.
    SUBTRIA_EXPECT(ctx, proc.applyTonePresetFromXml(parsed->toString()));
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampDriveParamId), 0.32f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampBlendParamId), 0.45f, 1.0e-4f);
    SUBTRIA_EXPECT(ctx, proc.getActivePresetName() == "My Finger");
    SUBTRIA_EXPECT(ctx, proc.getPublishedPresetIndex() == -1);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId), -3.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kOutputParamId), -12.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId), 0.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId), -4.0f, 1.0e-4f);
    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kBypassParamId), 1.0f, 1.0e-4f);

    // Invalid/future/corrupted tone XMLs must fail and preserve current Silk tone verbatim.
    SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(""));
    SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml("<not-valid"));
    SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml("<WrongRoot schemaVersion=\"1\"/>"));

    {
        auto futureXml = juce::XmlDocument::parse(silkXmlStr);
        futureXml->setAttribute("schemaVersion", 99);
        SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(futureXml->toString()));
    }
    {
        auto nanXml = juce::XmlDocument::parse(silkXmlStr);
        if (auto* child = nanXml->getChildByAttribute("id", subtria::dsp::kPreampDriveParamId))
            child->setAttribute("value", "NaN");
        SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(nanXml->toString()));
    }
    {
        auto outOfRangeXml = juce::XmlDocument::parse(silkXmlStr);
        if (auto* child = outOfRangeXml->getChildByAttribute("id", subtria::dsp::kEqBassDbParamId))
            child->setAttribute("value", "99.0");
        SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(outOfRangeXml->toString()));
    }
    {
        auto missingXml = juce::XmlDocument::parse(silkXmlStr);
        if (auto* child = missingXml->getChildByAttribute("id", subtria::dsp::kPreampDriveParamId))
            missingXml->removeChildElement(child, true);
        SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(missingXml->toString()));
    }

    SUBTRIA_EXPECT_NEAR(ctx, getParamPlain(proc.getValueTreeState(), subtria::dsp::kPreampDriveParamId), 0.32f, 1.0e-4f);
    SUBTRIA_EXPECT(ctx, proc.getActivePresetName() == "My Finger");
}

void test_plugin_preset_modified_indicator_scope(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    SUBTRIA_EXPECT(ctx, proc.getPublishedPresetIndex() == 0);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    // Editing Input, Global EQ, Master Output, and Bypass must NOT mark tone preset modified.
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kInputTrimParamId, 4.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqEnabledParamId, 1.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kGlobalEqLowDbParamId, -3.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kOutputParamId, -5.0f);
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kBypassParamId, 1.0f);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    // Selecting Silk clears modified and updates index.
    SUBTRIA_EXPECT(ctx, proc.selectFactoryPreset(1));
    SUBTRIA_EXPECT(ctx, proc.getPublishedPresetIndex() == 1);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    // Editing a Tone parameter marks modified; restoring it clears modified.
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kEqContourDbParamId, -4.5f);
    SUBTRIA_EXPECT(ctx, proc.isActivePresetModified());
    setParamNormalized(proc.getValueTreeState(), subtria::dsp::kEqContourDbParamId, -1.5f);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());

    SUBTRIA_EXPECT(ctx, proc.selectFactoryPreset(0));
    SUBTRIA_EXPECT(ctx, proc.getPublishedPresetIndex() == 0);
    SUBTRIA_EXPECT(ctx, !proc.isActivePresetModified());
}

void test_plugin_empty_block_before_restore(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    proc.prepareToPlay(48000.0, 128);
    juce::AudioBuffer<float> empty(2, 0);
    juce::MidiBuffer midi;
    proc.processBlock(empty, midi);
    const auto state = makeV1Blob("1", "0.0", "-12.0", "0.0");
    proc.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    juce::AudioBuffer<float> first(2, 128);
    first.clear();
    first.setSample(0, 0, 0.5f);
    proc.processBlock(first, midi);
    SUBTRIA_EXPECT_NEAR(ctx, first.getSample(0, 0), 0.5f * dbToLinDouble(-12.0), 1.0e-6f);
}

void test_plugin_ambiguous_preset_rejected(TestContext& ctx)
{
    SubtriaAudioProcessor proc;
    auto xml = juce::XmlDocument::parse(proc.exportCurrentTonePresetXml("Ambiguous"));
    auto* duplicate = xml->createNewChildElement("PARAM");
    duplicate->setAttribute("id", subtria::dsp::kPresetLevelDbParamId);
    duplicate->setAttribute("value", "12.0");
    SUBTRIA_EXPECT(ctx, !proc.applyTonePresetFromXml(xml->toString()));
    SUBTRIA_EXPECT(ctx, proc.getActivePresetName() == "Init");
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    TestContext ctx;
    ctx.run("test_plugin_metadata_and_bypass_parameter", test_plugin_metadata_and_bypass_parameter);
    ctx.run("test_plugin_supported_and_rejected_bus_layouts", test_plugin_supported_and_rejected_bus_layouts);
    ctx.run("test_plugin_default_path_and_gain_processing", test_plugin_default_path_and_gain_processing);
    ctx.run("test_plugin_bypass_and_processBlockBypassed", test_plugin_bypass_and_processBlockBypassed);
    ctx.run("test_plugin_state_save_restore_roundtrip", test_plugin_state_save_restore_roundtrip);
    ctx.run("test_plugin_state_corrupted_and_invalid_inputs", test_plugin_state_corrupted_and_invalid_inputs);
    ctx.run("test_plugin_valid_v1_state_restores_from_sample_zero", test_plugin_valid_v1_state_restores_from_sample_zero);
    ctx.run("test_plugin_realtime_state_switch_no_tearing_or_spike", test_plugin_realtime_state_switch_no_tearing_or_spike);
    ctx.run("test_plugin_concurrent_prepare_and_ui_status_reads", test_plugin_concurrent_prepare_and_ui_status_reads);
    ctx.run("test_plugin_multiple_instances_isolated", test_plugin_multiple_instances_isolated);
    ctx.run("test_plugin_variable_blocks_and_sample_rate_switches", test_plugin_variable_blocks_and_sample_rate_switches);
    ctx.run("test_plugin_v1_state_migration_preserves_neutral_sound", test_plugin_v1_state_migration_preserves_neutral_sound);
    ctx.run("test_plugin_preset_switch_preserves_input_global_and_bypass", test_plugin_preset_switch_preserves_input_global_and_bypass);
    ctx.run("test_plugin_tone_preset_xml_isolation_and_failure_recovery", test_plugin_tone_preset_xml_isolation_and_failure_recovery);
    ctx.run("test_plugin_preset_modified_indicator_scope", test_plugin_preset_modified_indicator_scope);
    ctx.run("test_plugin_empty_block_before_restore", test_plugin_empty_block_before_restore);
    ctx.run("test_plugin_ambiguous_preset_rejected", test_plugin_ambiguous_preset_rejected);
    return ctx.finish("subtria_plugin_tests");
}
