#include "TestHelpers.h"
#include "dsp/DelayLine.h"
#include "dsp/FactoryPresets.h"
#include "dsp/Parameters.h"
#include "dsp/ProcessorCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

namespace
{

using subtria::dsp::DelayLine;
using subtria::dsp::Parameters;
using subtria::dsp::ProcessorCore;
using subtria::dsp::ProcessSpec;
using subtria::dsp::kFactoryPresets;
using subtria::dsp::kInitPresetIndex;
using subtria::dsp::kSilkPresetIndex;
using subtria::dsp::linearToDb;
using subtria::test::TestContext;
using subtria::test::allFinite;
using subtria::test::dbToLinDouble;
using subtria::test::makeImpulse;
using subtria::test::makeSine;
using subtria::test::maxAbsDiff;
using subtria::test::peakDb;
using subtria::test::peakLinear;

constexpr std::array<double, 3> kSampleRates{44100.0, 48000.0, 96000.0};
constexpr std::array<int, 7> kBlockSizes{1, 31, 32, 33, 64, 127, 512};

Parameters makeLinearParams(float trimDb, float outputDb, bool bypass = false)
{
    Parameters p{};
    p.input.inputTrimDb = trimDb;
    p.global.outputDb = outputDb;
    p.instance.bypass = bypass;
    return p;
}

void processInBlocks(ProcessorCore& core,
                     std::vector<std::vector<float>>& buffers,
                     int blockSize,
                     const Parameters& params,
                     bool updateParamsPerBlock = true)
{
    const int numChannels = static_cast<int>(buffers.size());
    const int totalSamples = static_cast<int>(buffers[0].size());
    std::vector<float*> ptrs(static_cast<std::size_t>(numChannels), nullptr);

    int offset = 0;
    while (offset < totalSamples)
    {
        const int n = std::min(blockSize, totalSamples - offset);
        for (int ch = 0; ch < numChannels; ++ch)
            ptrs[static_cast<std::size_t>(ch)] = buffers[static_cast<std::size_t>(ch)].data() + offset;

        if (updateParamsPerBlock)
            core.setParameters(params, false);

        core.process(ptrs.data(), numChannels, n);
        offset += n;
    }
}

void processVariableBlocks(ProcessorCore& core,
                           std::vector<std::vector<float>>& buffers,
                           const std::vector<int>& pattern,
                           const Parameters& params,
                           bool updateParamsPerBlock = true)
{
    const int numChannels = static_cast<int>(buffers.size());
    const int totalSamples = static_cast<int>(buffers[0].size());
    std::vector<float*> ptrs(static_cast<std::size_t>(numChannels), nullptr);

    int offset = 0;
    std::size_t patIdx = 0u;
    while (offset < totalSamples)
    {
        const int block = pattern[patIdx % pattern.size()];
        ++patIdx;
        const int n = std::min(block, totalSamples - offset);
        for (int ch = 0; ch < numChannels; ++ch)
            ptrs[static_cast<std::size_t>(ch)] = buffers[static_cast<std::size_t>(ch)].data() + offset;

        if (updateParamsPerBlock)
            core.setParameters(params, false);

        core.process(ptrs.data(), numChannels, n);
        offset += n;
    }
}

double rmsLinear(const std::vector<float>& data, std::size_t start, std::size_t end)
{
    const std::size_t clampedEnd = std::min(end, data.size());
    if (start >= clampedEnd)
        return 0.0;
    double sumSq = 0.0;
    for (std::size_t i = start; i < clampedEnd; ++i)
        sumSq += static_cast<double>(data[i]) * static_cast<double>(data[i]);
    return std::sqrt(sumSq / static_cast<double>(clampedEnd - start));
}

double dftMagnitude(const std::vector<float>& data,
                    std::size_t start,
                    std::size_t count,
                    double sampleRate,
                    double freqHz)
{
    const double twoPi = 2.0 * std::numbers::pi_v<double>;
    double re = 0.0;
    double im = 0.0;
    for (std::size_t i = 0u; i < count; ++i)
    {
        const double window = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(count)));
        const double x = static_cast<double>(data[start + i]) * window;
        const double phase = twoPi * freqHz * static_cast<double>(i) / sampleRate;
        re += x * std::cos(phase);
        im -= x * std::sin(phase);
    }
    return std::sqrt(re * re + im * im);
}

// ============================================================================
// Stage 1 Core + Review Regression Tests (13)
// ============================================================================

void test_default_path_impulse_identity(TestContext& ctx)
{
    float worstErr = 0.0f;
    for (double sr : kSampleRates)
    {
        for (int numChannels : {1, 2})
        {
            for (std::size_t impulsePos : {std::size_t{0}, std::size_t{257}})
            {
                ProcessorCore core;
                core.prepare(ProcessSpec{sr, 512, numChannels});
                const Parameters params{};
                core.setParameters(params, true);

                constexpr std::size_t kLen = 1024u;
                std::vector<std::vector<float>> ref(static_cast<std::size_t>(numChannels));
                std::vector<std::vector<float>> io(static_cast<std::size_t>(numChannels));
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    ref[static_cast<std::size_t>(ch)] = makeImpulse(kLen, impulsePos, ch == 0 ? 1.0f : -0.75f);
                    io[static_cast<std::size_t>(ch)] = ref[static_cast<std::size_t>(ch)];
                }

                processInBlocks(core, io, 128, params);
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float err = maxAbsDiff(ref[static_cast<std::size_t>(ch)], io[static_cast<std::size_t>(ch)]);
                    worstErr = std::max(worstErr, err);
                    SUBTRIA_EXPECT(ctx, err <= 1.0e-6f);
                }
            }
        }
    }
    std::cout << "  max_abs_err=" << worstErr << "\n";
}

void test_default_path_silence_identity(TestContext& ctx)
{
    float worstPeak = 0.0f;
    for (double sr : kSampleRates)
    {
        for (int numChannels : {1, 2})
        {
            ProcessorCore core;
            core.prepare(ProcessSpec{sr, 512, numChannels});
            const Parameters params{};
            core.setParameters(params, true);

            std::vector<std::vector<float>> io(static_cast<std::size_t>(numChannels), std::vector<float>(2048u, 0.0f));
            processInBlocks(core, io, 256, params);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float p = peakLinear(io[static_cast<std::size_t>(ch)]);
                worstPeak = std::max(worstPeak, p);
                SUBTRIA_EXPECT(ctx, p == 0.0f);
            }
        }
    }
    std::cout << "  max_silence_peak=" << worstPeak << "\n";
}

void test_default_path_sine_minus18dbfs_identity(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    float worstErr = 0.0f;
    for (double sr : kSampleRates)
    {
        for (double freqHz : {82.41, 1000.0})
        {
            ProcessorCore core;
            core.prepare(ProcessSpec{sr, 512, 2});
            const Parameters params{};
            core.setParameters(params, true);

            const std::size_t len = static_cast<std::size_t>(sr * 0.1);
            std::vector<std::vector<float>> ref{
                makeSine(len, sr, freqHz, minus18),
                makeSine(len, sr, freqHz * 1.5, minus18)
            };
            auto io = ref;
            processInBlocks(core, io, 256, params);

            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float err = maxAbsDiff(ref[ch], io[ch]);
                worstErr = std::max(worstErr, err);
                SUBTRIA_EXPECT(ctx, err <= 1.0e-6f);
            }
        }
    }
    std::cout << "  max_abs_err=" << worstErr << "\n";
}

void test_gain_trim_plus6_output_minus3(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    for (int numChannels : {1, 2})
    {
        constexpr double sr = 48000.0;
        ProcessorCore core;
        core.prepare(ProcessSpec{sr, 512, numChannels});
        core.setParameters(makeLinearParams(0.0f, 0.0f, false), true);

        const Parameters target = makeLinearParams(6.0f, -3.0f, false);
        core.setParameters(target, false);

        const std::size_t totalLen = static_cast<std::size_t>(sr * 0.25);
        std::vector<std::vector<float>> io(static_cast<std::size_t>(numChannels),
                                           makeSine(totalLen, sr, 1000.0, minus18));
        processInBlocks(core, io, 64, target);

        const std::size_t settle = static_cast<std::size_t>(sr * 0.05);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float measuredDb = peakDb(io[static_cast<std::size_t>(ch)], settle, totalLen);
            SUBTRIA_EXPECT_NEAR(ctx, measuredDb, -15.0f, 0.1f);
            if (numChannels == 2 && ch == 0)
                std::cout << std::fixed << std::setprecision(4)
                          << "  stereo_steady_peak_dbfs=" << measuredDb << "\n";
        }
    }
}

void test_channel_isolation_mono_and_stereo(TestContext& ctx)
{
    constexpr std::size_t kLen = 512u;
    constexpr std::size_t kPos = 37u;

    {
        ProcessorCore core;
        core.prepare(ProcessSpec{48000.0, 512, 1});
        const Parameters params = makeLinearParams(0.0f, 0.0f, false);
        core.setParameters(params, true);
        std::vector<std::vector<float>> io{makeImpulse(kLen, kPos, 0.8f)};
        auto ref = io;
        processInBlocks(core, io, 64, params);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
    }

    for (int activeCh : {0, 1})
    {
        ProcessorCore core;
        core.prepare(ProcessSpec{48000.0, 512, 2});
        const Parameters params = makeLinearParams(0.0f, 0.0f, false);
        core.setParameters(params, true);

        std::vector<std::vector<float>> io(2u, std::vector<float>(kLen, 0.0f));
        io[static_cast<std::size_t>(activeCh)] = makeImpulse(kLen, kPos, 0.9f);
        auto ref = io;

        processInBlocks(core, io, 64, params);
        const int otherCh = 1 - activeCh;
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[static_cast<std::size_t>(activeCh)], io[static_cast<std::size_t>(activeCh)]) <= 1.0e-6f);
        SUBTRIA_EXPECT(ctx, peakLinear(io[static_cast<std::size_t>(otherCh)]) == 0.0f);
    }
}

void test_block_size_invariance_static_and_ramping(TestContext& ctx)
{
    float worstStaticDiff = 0.0f;
    float worstRampDiff = 0.0f;
    const float minus18 = dbToLinDouble(-18.0);
    const std::vector<int> variablePattern{1, 31, 3, 64, 17, 127, 32, 33, 512, 7};

    for (double sr : kSampleRates)
    {
        const std::size_t len = 2048u;
        const std::vector<std::vector<float>> source{
            makeSine(len, sr, 82.41, minus18),
            makeSine(len, sr, 440.0, minus18 * 0.8f)
        };

        {
            const Parameters staticParams = makeLinearParams(3.5f, -2.25f, false);
            ProcessorCore refCore;
            refCore.prepare(ProcessSpec{sr, 2048, 2});
            refCore.setParameters(staticParams, true);
            auto refOut = source;
            processInBlocks(refCore, refOut, 2048, staticParams);

            for (int bs : kBlockSizes)
            {
                ProcessorCore core;
                core.prepare(ProcessSpec{sr, bs, 2});
                core.setParameters(staticParams, true);
                auto out = source;
                processInBlocks(core, out, bs, staticParams);
                for (std::size_t ch = 0u; ch < 2u; ++ch)
                {
                    const float d = maxAbsDiff(refOut[ch], out[ch]);
                    worstStaticDiff = std::max(worstStaticDiff, d);
                    SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
                }
            }

            ProcessorCore varCore;
            varCore.prepare(ProcessSpec{sr, 512, 2});
            varCore.setParameters(staticParams, true);
            auto varOut = source;
            processVariableBlocks(varCore, varOut, variablePattern, staticParams);
            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float d = maxAbsDiff(refOut[ch], varOut[ch]);
                worstStaticDiff = std::max(worstStaticDiff, d);
                SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
            }

            std::vector<std::vector<float>> silence(2u, std::vector<float>(256u, 0.0f));
            processInBlocks(varCore, silence, 31, staticParams);
            varCore.reset();
            varCore.prepare(ProcessSpec{sr, 127, 2});
            varCore.setParameters(staticParams, true);
            auto afterReset = source;
            processVariableBlocks(varCore, afterReset, variablePattern, staticParams);
            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float d = maxAbsDiff(refOut[ch], afterReset[ch]);
                worstStaticDiff = std::max(worstStaticDiff, d);
                SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
            }
        }

        {
            const Parameters initial = makeLinearParams(0.0f, 0.0f, false);
            const Parameters target = makeLinearParams(6.0f, -3.0f, false);

            ProcessorCore refCore;
            refCore.prepare(ProcessSpec{sr, 2048, 2});
            refCore.setParameters(initial, true);
            refCore.setParameters(target, false);
            auto refOut = source;
            processInBlocks(refCore, refOut, 2048, target, true);

            for (int bs : kBlockSizes)
            {
                ProcessorCore core;
                core.prepare(ProcessSpec{sr, bs, 2});
                core.setParameters(initial, true);
                core.setParameters(target, false);
                auto out = source;
                processInBlocks(core, out, bs, target, true);
                for (std::size_t ch = 0u; ch < 2u; ++ch)
                {
                    const float d = maxAbsDiff(refOut[ch], out[ch]);
                    worstRampDiff = std::max(worstRampDiff, d);
                    SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
                }
            }

            ProcessorCore varCore;
            varCore.prepare(ProcessSpec{sr, 512, 2});
            varCore.setParameters(initial, true);
            varCore.setParameters(target, false);
            auto varOut = source;
            processVariableBlocks(varCore, varOut, variablePattern, target, true);
            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float d = maxAbsDiff(refOut[ch], varOut[ch]);
                worstRampDiff = std::max(worstRampDiff, d);
                SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
            }
        }
    }

    std::cout << "  worst_static_diff=" << worstStaticDiff
              << " worst_ramp_diff=" << worstRampDiff << "\n";
}

void test_bypass_exact_identity_under_extreme_gain(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    const std::size_t len = 4800u;

    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});
    Parameters bypassed = makeLinearParams(24.0f, 24.0f, true);
    bypassed.tone = kFactoryPresets[kSilkPresetIndex].tone;
    bypassed.global.globalEqEnabled = true;
    bypassed.global.globalLowDb = -12.0f;
    core.setParameters(bypassed, true);

    std::vector<std::vector<float>> ref{
        makeSine(len, sr, 55.0, minus18),
        makeSine(len, sr, 1000.0, minus18)
    };
    auto io = ref;

    int offset = 0;
    std::array<float, 4> gains{-24.0f, 24.0f, 12.0f, -6.0f};
    std::size_t step = 0u;
    while (offset < static_cast<int>(len))
    {
        const int n = std::min(128, static_cast<int>(len) - offset);
        const float g = gains[step % gains.size()];
        ++step;
        Parameters swept = bypassed;
        swept.input.inputTrimDb = g;
        swept.global.outputDb = -g;
        core.setParameters(swept, false);
        std::array<float*, 2> ptrs{io[0].data() + offset, io[1].data() + offset};
        core.process(ptrs.data(), 2, n);
        offset += n;
    }

    float worstErr = 0.0f;
    for (std::size_t ch = 0u; ch < 2u; ++ch)
    {
        const float err = maxAbsDiff(ref[ch], io[ch]);
        worstErr = std::max(worstErr, err);
        SUBTRIA_EXPECT(ctx, err <= 1.0e-6f);
    }

    const Parameters active = makeLinearParams(6.0f, -3.0f, false);
    const std::size_t activeLen = static_cast<std::size_t>(sr * 0.1);
    std::vector<std::vector<float>> activeIo{
        makeSine(activeLen, sr, 1000.0, minus18),
        makeSine(activeLen, sr, 1000.0, minus18)
    };
    core.setParameters(active, false);
    processInBlocks(core, activeIo, 64, active);
    const std::size_t settle = static_cast<std::size_t>(sr * 0.05);
    SUBTRIA_EXPECT_NEAR(ctx, peakDb(activeIo[0], settle, activeLen), -15.0f, 0.1f);
    SUBTRIA_EXPECT_NEAR(ctx, peakDb(activeIo[1], settle, activeLen), -15.0f, 0.1f);

    std::cout << "  bypass_max_abs_err=" << worstErr << "\n";
}

void test_bypass_transition_smooth_no_click(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    const std::size_t segLen = 2400u;
    const std::size_t totalLen = segLen * 3u;

    std::vector<std::vector<float>> io{
        makeSine(totalLen, sr, 100.0, minus18),
        makeSine(totalLen, sr, 100.0, minus18)
    };
    auto rawRef = io;

    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});
    core.setParameters(makeLinearParams(6.0f, 0.0f, false), true);

    for (int offset = 0; offset < static_cast<int>(totalLen); offset += 64)
    {
        const int n = std::min(64, static_cast<int>(totalLen) - offset);
        const bool isBypassed = (offset >= static_cast<int>(segLen) && offset < static_cast<int>(segLen * 2u));
        core.setParameters(makeLinearParams(6.0f, 0.0f, isBypassed), false);
        std::array<float*, 2> ptrs{io[0].data() + offset, io[1].data() + offset};
        core.process(ptrs.data(), 2, n);
    }

    float maxDelta = 0.0f;
    for (std::size_t i = 1u; i < totalLen; ++i)
        maxDelta = std::max(maxDelta, std::abs(io[0][i] - io[0][i - 1u]));

    SUBTRIA_EXPECT(ctx, maxDelta < 0.01f);
    SUBTRIA_EXPECT(ctx, allFinite(io[0]));

    const std::size_t rampMargin = static_cast<std::size_t>(sr * 0.015);
    float bypassErr = 0.0f;
    for (std::size_t i = segLen + rampMargin; i < segLen * 2u; ++i)
        bypassErr = std::max(bypassErr, std::abs(io[0][i] - rawRef[0][i]));
    SUBTRIA_EXPECT(ctx, bypassErr <= 1.0e-6f);
    SUBTRIA_EXPECT_NEAR(ctx, peakDb(io[0], segLen * 2u + rampMargin, totalLen), -12.0f, 0.1f);

    std::cout << "  transition_max_delta=" << maxDelta << " steady_bypass_err=" << bypassErr << "\n";
}

void test_delay_line_alignment_zero_and_nonzero(TestContext& ctx)
{
    for (int delaySamples : {0, 1, 16, 64})
    {
        DelayLine dl;
        dl.prepare(64);
        dl.setDelaySamples(delaySamples);

        constexpr std::size_t kLen = 160u;
        constexpr std::size_t kImpulseIdx = 20u;
        auto in = makeImpulse(kLen, kImpulseIdx, 0.875f);
        std::vector<float> out(kLen, 0.0f);
        for (std::size_t i = 0u; i < kLen; ++i)
            out[i] = dl.processSample(in[i]);

        const std::size_t expectedIdx = kImpulseIdx + static_cast<std::size_t>(delaySamples);
        for (std::size_t i = 0u; i < kLen; ++i)
        {
            const float expected = (i == expectedIdx) ? 0.875f : 0.0f;
            SUBTRIA_EXPECT(ctx, out[i] == expected);
        }
    }
}

void test_nan_inf_sanitization_and_recovery(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});

    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float pinf = std::numeric_limits<float>::infinity();
    const float ninf = -std::numeric_limits<float>::infinity();
    const float subnormal = std::numeric_limits<float>::denorm_min() * 4.0f;

    core.setParameters(makeLinearParams(qnan, pinf, false), true);
    const auto sanitized = core.getParameters();
    SUBTRIA_EXPECT(ctx, std::isfinite(sanitized.input.inputTrimDb) && sanitized.input.inputTrimDb == 0.0f);
    SUBTRIA_EXPECT(ctx, std::isfinite(sanitized.global.outputDb) && sanitized.global.outputDb == 0.0f);

    std::vector<std::vector<float>> dirty(2u, std::vector<float>(128u, 0.0f));
    dirty[0][0] = qnan;
    dirty[0][1] = pinf;
    dirty[0][2] = ninf;
    dirty[0][3] = subnormal;
    dirty[1][5] = -subnormal;
    dirty[1][6] = qnan;
    dirty[1][7] = pinf;

    processInBlocks(core, dirty, 64, makeLinearParams(0.0f, 0.0f, false));
    SUBTRIA_EXPECT(ctx, allFinite(dirty[0]));
    SUBTRIA_EXPECT(ctx, allFinite(dirty[1]));
    SUBTRIA_EXPECT(ctx, dirty[0][0] == 0.0f && dirty[0][1] == 0.0f && dirty[0][2] == 0.0f);
    SUBTRIA_EXPECT(ctx, dirty[0][3] == 0.0f && dirty[1][5] == 0.0f);

    const float minus18 = dbToLinDouble(-18.0);
    std::vector<std::vector<float>> ref{
        makeSine(512u, sr, 220.0, minus18),
        makeSine(512u, sr, 330.0, minus18)
    };
    auto clean = ref;
    processInBlocks(core, clean, 64, makeLinearParams(0.0f, 0.0f, false));
    SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], clean[0]) <= 1.0e-6f);
    SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[1], clean[1]) <= 1.0e-6f);
}

void test_sample_rate_change_and_reset_recovery(TestContext& ctx)
{
    ProcessorCore core;
    const float minus18 = dbToLinDouble(-18.0);

    for (double sr : {44100.0, 96000.0, 48000.0, 44100.0})
    {
        core.prepare(ProcessSpec{sr, 512, 2});
        core.setParameters(makeLinearParams(24.0f, -24.0f, true), false);
        core.setParameters(makeLinearParams(-24.0f, 24.0f, false), false);
        core.reset();

        const Parameters params = makeLinearParams(0.0f, 0.0f, false);
        core.setParameters(params, true);
        std::vector<std::vector<float>> ref{
            makeSine(512u, sr, 100.0, minus18),
            makeSine(512u, sr, 100.0, minus18)
        };
        auto io = ref;
        processInBlocks(core, io, 33, params);
        SUBTRIA_EXPECT(ctx, allFinite(io[0]));
        SUBTRIA_EXPECT(ctx, allFinite(io[1]));
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[1], io[1]) <= 1.0e-6f);
    }
}

void test_meter_post_trim_and_output_readings(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});
    const Parameters params = makeLinearParams(6.0f, -3.0f, false);
    core.setParameters(params, true);

    std::vector<std::vector<float>> io{
        makeSine(4800u, sr, 1000.0, minus18),
        makeSine(4800u, sr, 1000.0, minus18 * 0.5f)
    };
    processInBlocks(core, io, 512, params);

    const float inPeakDbL = linearToDb(core.consumeInputPeakLinear(0));
    const float outPeakDbL = linearToDb(core.consumeOutputPeakLinear(0));
    const float inPeakDbR = linearToDb(core.peekInputPeakLinear(1));
    const float outPeakDbR = linearToDb(core.peekOutputPeakLinear(1));

    SUBTRIA_EXPECT_NEAR(ctx, inPeakDbL, -12.0f, 0.1f);
    SUBTRIA_EXPECT_NEAR(ctx, outPeakDbL, -15.0f, 0.1f);
    SUBTRIA_EXPECT_NEAR(ctx, inPeakDbR, -18.0206f, 0.1f);
    SUBTRIA_EXPECT_NEAR(ctx, outPeakDbR, -21.0206f, 0.1f);

    SUBTRIA_EXPECT(ctx, core.consumeInputPeakLinear(0) == 0.0f);
    SUBTRIA_EXPECT(ctx, core.consumeOutputPeakLinear(0) == 0.0f);

    core.reset();
    SUBTRIA_EXPECT(ctx, core.peekInputPeakLinear(0) == 0.0f);
    SUBTRIA_EXPECT(ctx, core.peekOutputPeakLinear(0) == 0.0f);

    std::cout << std::fixed << std::setprecision(4)
              << "  meter_in_post_trim_L=" << inPeakDbL << "dBFS"
              << " meter_out_L=" << outPeakDbL << "dBFS\n";
}

void test_opposite_gain_transition_unity_invariance(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    const std::vector<int> variablePattern{1, 31, 64, 17, 127, 33, 512, 7};
    float worstErr = 0.0f;

    for (double sr : kSampleRates)
    {
        for (float g : {6.0f, 12.0f, 24.0f})
        {
            for (int numChannels : {1, 2})
            {
                const std::size_t blockLen = 512u;
                const std::size_t settleLen = static_cast<std::size_t>(std::ceil(sr * 0.04));
                const std::size_t totalLen = blockLen + settleLen;

                std::vector<std::vector<float>> ref(static_cast<std::size_t>(numChannels),
                                                    std::vector<float>(totalLen, minus18));
                auto io = ref;

                ProcessorCore core;
                core.prepare(ProcessSpec{sr, 512, numChannels});
                core.setParameters(makeLinearParams(g, -g, false), true);

                std::vector<float*> ptrs(static_cast<std::size_t>(numChannels), nullptr);
                for (int ch = 0; ch < numChannels; ++ch)
                    ptrs[static_cast<std::size_t>(ch)] = io[static_cast<std::size_t>(ch)].data();
                core.process(ptrs.data(), numChannels, static_cast<int>(blockLen));

                const Parameters flipped = makeLinearParams(-g, g, false);
                core.setParameters(flipped, false);

                int offset = static_cast<int>(blockLen);
                std::size_t patIdx = 0u;
                while (offset < static_cast<int>(totalLen))
                {
                    const int n = std::min(variablePattern[patIdx % variablePattern.size()],
                                           static_cast<int>(totalLen) - offset);
                    ++patIdx;
                    for (int ch = 0; ch < numChannels; ++ch)
                        ptrs[static_cast<std::size_t>(ch)] = io[static_cast<std::size_t>(ch)].data() + offset;

                    core.setParameters(flipped, false);
                    core.process(ptrs.data(), numChannels, n);
                    offset += n;
                }

                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float err = maxAbsDiff(ref[static_cast<std::size_t>(ch)], io[static_cast<std::size_t>(ch)]);
                    worstErr = std::max(worstErr, err);
                    SUBTRIA_EXPECT(ctx, err <= 1.0e-6f);
                }
            }
        }
    }

    std::cout << std::scientific << std::setprecision(3)
              << "  opposite_gain_max_abs_err=" << worstErr << std::defaultfloat << "\n";
}

// ============================================================================
// Stage 2A Common Preamp, EQ, Presets, and Phase Coherence Tests (7)
// ============================================================================

void test_init_preset_neutral_identity(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    Parameters initParams{};
    initParams.tone = kFactoryPresets[kInitPresetIndex].tone;

    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});
    core.setParameters(initParams, true);

    std::vector<std::vector<float>> ref{
        makeImpulse(1024u, 64u, 0.9f),
        makeSine(1024u, sr, 82.41, minus18)
    };
    auto io = ref;
    processInBlocks(core, io, 128, initParams);

    SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
    SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[1], io[1]) <= 1.0e-6f);
}

void test_common_engine_preset_name_invariance(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    Parameters fromFactory{};
    fromFactory.tone = kFactoryPresets[kSilkPresetIndex].tone;

    Parameters manual{};
    manual.tone.drive = 0.32f;
    manual.tone.blend = 0.45f;
    manual.tone.punch = 0.30f;
    manual.tone.harmonics = 0.55f;
    manual.tone.touch = 0.65f;
    manual.tone.lowProtectHz = 140.0f;
    manual.tone.bassDb = 1.5f;
    manual.tone.contourDb = -1.5f;
    manual.tone.trebleDb = 2.0f;
    manual.tone.midFreqHz = 420.0f;
    manual.tone.midQ = 1.1f;
    manual.tone.presetLevelDb = 0.0f;

    ProcessorCore coreA;
    ProcessorCore coreB;
    coreA.prepare(ProcessSpec{sr, 512, 2});
    coreB.prepare(ProcessSpec{sr, 512, 2});
    coreA.setParameters(fromFactory, true);
    coreB.setParameters(manual, true);

    std::vector<std::vector<float>> outA{
        makeSine(4096u, sr, 82.41, minus18),
        makeSine(4096u, sr, 164.81, minus18)
    };
    auto outB = outA;
    processInBlocks(coreA, outA, 128, fromFactory);
    processInBlocks(coreB, outB, 128, manual);

    const float diff = std::max(maxAbsDiff(outA[0], outB[0]), maxAbsDiff(outA[1], outB[1]));
    SUBTRIA_EXPECT(ctx, diff == 0.0f);
    std::cout << "  preset_name_invariance_diff=" << diff << "\n";
}

void test_silk_touch_dynamics_and_harmonics(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    constexpr double f0 = 200.0;
    const std::size_t settle = 4800u;
    const std::size_t dftLen = 4800u;
    const std::size_t totalLen = settle + dftLen;

    Parameters p{};
    p.tone = kFactoryPresets[kSilkPresetIndex].tone;
    p.tone.bassDb = 0.0f;
    p.tone.contourDb = 0.0f;
    p.tone.trebleDb = 0.0f;
    p.tone.punch = 0.0f;

    auto measureHarmRatio = [&](double levelDb)
    {
        ProcessorCore core;
        core.prepare(ProcessSpec{sr, 512, 1});
        core.setParameters(p, true);
        std::vector<std::vector<float>> io{makeSine(totalLen, sr, f0, dbToLinDouble(levelDb))};
        processInBlocks(core, io, 256, p);
        const double h1 = dftMagnitude(io[0], settle, dftLen, sr, f0);
        const double h2 = dftMagnitude(io[0], settle, dftLen, sr, f0 * 2.0);
        const double h3 = dftMagnitude(io[0], settle, dftLen, sr, f0 * 3.0);
        return std::sqrt(h2 * h2 + h3 * h3) / std::max(h1, 1.0e-12);
    };

    const double ratioSoft = measureHarmRatio(-30.0);
    const double ratioHard = measureHarmRatio(-12.0);
    SUBTRIA_EXPECT(ctx, ratioHard > ratioSoft * 2.0);

    // Punch transient boost check (with Comp Off / Blend 0%)
    std::vector<float> burst(4800u, 0.0f);
    for (std::size_t i = 0u; i < 4800u; ++i)
    {
        const float amp = (i >= 480u) ? dbToLinDouble(-18.0) : 0.0f;
        burst[i] = amp * static_cast<float>(std::sin(2.0 * std::numbers::pi_v<double> * 200.0 * static_cast<double>(i) / sr));
    }

    Parameters noPunch{};
    Parameters withPunch{};
    withPunch.tone.punch = 1.0f;

    ProcessorCore c0;
    ProcessorCore c1;
    c0.prepare(ProcessSpec{sr, 512, 1});
    c1.prepare(ProcessSpec{sr, 512, 1});
    c0.setParameters(noPunch, true);
    c1.setParameters(withPunch, true);
    std::vector<std::vector<float>> out0{burst};
    std::vector<std::vector<float>> out1{burst};
    processInBlocks(c0, out0, 64, noPunch);
    processInBlocks(c1, out1, 64, withPunch);

    const float attackPeak0 = peakLinear(out0[0], 480u, 960u);
    const float attackPeak1 = peakLinear(out1[0], 480u, 960u);
    SUBTRIA_EXPECT(ctx, attackPeak1 > attackPeak0 * 1.15f);

    std::cout << std::fixed << std::setprecision(4)
              << "  silk_harm_ratio_m30=" << ratioSoft
              << " m12=" << ratioHard
              << " punch_attack_ratio=" << (attackPeak1 / attackPeak0) << "\n";
}

void test_blend_zero_independence_and_low_end_phase_coherence(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);

    // Part A: Blend 0% must ignore Drive, Harmonics, and Touch completely.
    {
        Parameters a{};
        a.tone.blend = 0.0f;
        a.tone.drive = 0.0f;
        a.tone.harmonics = 0.0f;
        a.tone.touch = 0.0f;
        a.tone.punch = 0.35f;
        a.tone.trebleDb = 2.0f;

        Parameters b = a;
        b.tone.drive = 1.0f;
        b.tone.harmonics = 1.0f;
        b.tone.touch = 1.0f;

        ProcessorCore cA;
        ProcessorCore cB;
        cA.prepare(ProcessSpec{sr, 512, 2});
        cB.prepare(ProcessSpec{sr, 512, 2});
        cA.setParameters(a, true);
        cB.setParameters(b, true);

        std::vector<std::vector<float>> outA{
            makeSine(4096u, sr, 82.41, minus18),
            makeSine(4096u, sr, 440.0, minus18)
        };
        auto outB = outA;
        processInBlocks(cA, outA, 128, a);
        processInBlocks(cB, outB, 128, b);

        SUBTRIA_EXPECT(ctx, maxAbsDiff(outA[0], outB[0]) == 0.0f);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(outA[1], outB[1]) == 0.0f);
    }

    // Part B: Low-level sweep at 30.87, 41.20, 55, 82.41, 140 Hz across Blend 0/25/50/75/100%.
    float worstDipDb = 0.0f;
    const float lowAmp = dbToLinDouble(-42.0);
    for (double freqHz : {30.87, 41.20, 55.0, 82.41, 140.0})
    {
        const std::size_t totalLen = static_cast<std::size_t>(sr * 0.4);
        const std::size_t settle = static_cast<std::size_t>(sr * 0.15);
        const auto sine = makeSine(totalLen, sr, freqHz, lowAmp);

        double refRms = 0.0;
        for (float blend : {0.0f, 0.25f, 0.50f, 0.75f, 1.0f})
        {
            Parameters p{};
            p.tone.drive = 0.5f;
            p.tone.harmonics = 0.6f;
            p.tone.touch = 0.6f;
            p.tone.lowProtectHz = 140.0f;
            p.tone.blend = blend;

            ProcessorCore core;
            core.prepare(ProcessSpec{sr, 512, 1});
            core.setParameters(p, true);
            std::vector<std::vector<float>> io{sine};
            processInBlocks(core, io, 256, p);
            const double r = rmsLinear(io[0], settle, totalLen);

            if (blend == 0.0f)
                refRms = r;

            const float diffDb = static_cast<float>(20.0 * std::log10(std::max(r, 1.0e-12) / std::max(refRms, 1.0e-12)));
            worstDipDb = std::min(worstDipDb, diffDb);
            SUBTRIA_EXPECT(ctx, std::abs(diffDb) <= 0.1f);
        }
    }

    std::cout << std::fixed << std::setprecision(5)
              << "  blend_sweep_worst_dip_db=" << worstDipDb << "\n";
}

void test_tone_eq_and_global_eq_response_and_flat_identity(TestContext& ctx)
{
    constexpr double sr = 48000.0;
    const float minus18 = dbToLinDouble(-18.0);
    const std::size_t totalLen = static_cast<std::size_t>(sr * 0.25);
    const std::size_t settle = static_cast<std::size_t>(sr * 0.08);

    // Global EQ Off vs Global EQ On (Flat) must be identical.
    {
        Parameters off{};
        Parameters onFlat{};
        onFlat.global.globalEqEnabled = true;

        ProcessorCore c0;
        ProcessorCore c1;
        c0.prepare(ProcessSpec{sr, 512, 1});
        c1.prepare(ProcessSpec{sr, 512, 1});
        c0.setParameters(off, true);
        c1.setParameters(onFlat, true);

        std::vector<std::vector<float>> o0{makeSine(2048u, sr, 120.0, minus18)};
        auto o1 = o0;
        processInBlocks(c0, o0, 128, off);
        processInBlocks(c1, o1, 128, onFlat);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(o0[0], o1[0]) == 0.0f);
    }

    auto measureGainDb = [&](const Parameters& p, double freqHz)
    {
        ProcessorCore core;
        core.prepare(ProcessSpec{sr, 512, 1});
        core.setParameters(p, true);
        const auto sine = makeSine(totalLen, sr, freqHz, minus18);
        std::vector<std::vector<float>> io{sine};
        processInBlocks(core, io, 128, p);
        const double inRms = rmsLinear(sine, settle, totalLen);
        const double outRms = rmsLinear(io[0], settle, totalLen);
        return static_cast<float>(20.0 * std::log10(outRms / inRms));
    };

    // Global EQ: 120 Hz -3 dB cut must cut 120 Hz accurately and leave 4 kHz flat.
    Parameters gCut{};
    gCut.global.globalEqEnabled = true;
    gCut.global.globalLowFreqHz = 120.0f;
    gCut.global.globalLowDb = -3.0f;
    const float g120 = measureGainDb(gCut, 120.0);
    const float g4k = measureGainDb(gCut, 4000.0);
    SUBTRIA_EXPECT_NEAR(ctx, g120, -3.0f, 0.15f);
    SUBTRIA_EXPECT_NEAR(ctx, g4k, 0.0f, 0.1f);

    // Tone EQ check: Contour 420 Hz -3 dB.
    Parameters contourCut{};
    contourCut.tone.midFreqHz = 420.0f;
    contourCut.tone.midQ = 1.1f;
    contourCut.tone.contourDb = -3.0f;
    const float c420 = measureGainDb(contourCut, 420.0);
    SUBTRIA_EXPECT_NEAR(ctx, c420, -3.0f, 0.15f);

    std::cout << std::fixed << std::setprecision(3)
              << "  global_120Hz=" << g120 << "dB global_4kHz=" << g4k
              << "dB tone_contour_420Hz=" << c420 << "dB\n";
}

void test_stage2a_silk_block_invariance_and_nan_recovery(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    const std::vector<int> variablePattern{1, 31, 3, 64, 17, 127, 32, 33, 512, 7};
    float worstDiff = 0.0f;

    Parameters silkGlobal{};
    silkGlobal.tone = kFactoryPresets[kSilkPresetIndex].tone;
    silkGlobal.global.globalEqEnabled = true;
    silkGlobal.global.globalLowCutHz = 35.0f;
    silkGlobal.global.globalLowFreqHz = 120.0f;
    silkGlobal.global.globalLowDb = -3.0f;
    silkGlobal.global.globalHighFreqHz = 4000.0f;
    silkGlobal.global.globalHighDb = 1.5f;

    for (double sr : kSampleRates)
    {
        const std::vector<std::vector<float>> source{
            makeSine(2048u, sr, 82.41, minus18),
            makeSine(2048u, sr, 330.0, minus18)
        };

        ProcessorCore refCore;
        refCore.prepare(ProcessSpec{sr, 2048, 2});
        refCore.setParameters(silkGlobal, true);
        auto refOut = source;
        processInBlocks(refCore, refOut, 2048, silkGlobal);

        for (int bs : kBlockSizes)
        {
            ProcessorCore core;
            core.prepare(ProcessSpec{sr, bs, 2});
            core.setParameters(silkGlobal, true);
            auto out = source;
            processInBlocks(core, out, bs, silkGlobal);
            for (std::size_t ch = 0u; ch < 2u; ++ch)
            {
                const float d = maxAbsDiff(refOut[ch], out[ch]);
                worstDiff = std::max(worstDiff, d);
                SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
            }
        }

        ProcessorCore varCore;
        varCore.prepare(ProcessSpec{sr, 512, 2});
        varCore.setParameters(silkGlobal, true);
        auto varOut = source;
        processVariableBlocks(varCore, varOut, variablePattern, silkGlobal);
        for (std::size_t ch = 0u; ch < 2u; ++ch)
        {
            const float d = maxAbsDiff(refOut[ch], varOut[ch]);
            worstDiff = std::max(worstDiff, d);
            SUBTRIA_EXPECT(ctx, d <= 1.0e-6f);
        }

        // Inject NaN/Inf/subnormal into active stateful filters + preamp; must stay finite and self-heal.
        std::vector<std::vector<float>> dirty(2u, std::vector<float>(128u, 0.0f));
        dirty[0][0] = std::numeric_limits<float>::quiet_NaN();
        dirty[0][1] = std::numeric_limits<float>::infinity();
        dirty[1][2] = -std::numeric_limits<float>::infinity();
        dirty[1][3] = std::numeric_limits<float>::denorm_min();
        processInBlocks(varCore, dirty, 64, silkGlobal);
        SUBTRIA_EXPECT(ctx, allFinite(dirty[0]) && allFinite(dirty[1]));

        // After settling clean silence beyond the 5 Hz DC blocker time constant (~32 ms),
        // output must decay cleanly to silence (no latched NaN/Inf).
        const std::size_t tailLen = static_cast<std::size_t>(sr * 0.4);
        std::vector<std::vector<float>> tail(2u, std::vector<float>(tailLen, 0.0f));
        processInBlocks(varCore, tail, 128, silkGlobal);
        SUBTRIA_EXPECT(ctx, allFinite(tail[0]) && allFinite(tail[1]));
        const float tailPeak = peakLinear(tail[0], tailLen - 1024u, tailLen);
        if (tailPeak >= 1.0e-4f)
            std::cout << "  unexpected_tail_peak_sr_" << sr << "=" << tailPeak << "\n";
        SUBTRIA_EXPECT(ctx, tailPeak < 1.0e-4f);
    }

    std::cout << std::scientific << std::setprecision(3)
              << "  silk_global_worst_block_diff=" << worstDiff << std::defaultfloat << "\n";
}

void test_three_way_opposite_gain_transition_unity(TestContext& ctx)
{
    const float minus18 = dbToLinDouble(-18.0);
    const std::vector<int> variablePattern{1, 31, 64, 17, 127, 33, 512, 7};
    float worstErr = 0.0f;

    for (double sr : kSampleRates)
    {
        const std::size_t blockLen = 512u;
        const std::size_t settleLen = static_cast<std::size_t>(std::ceil(sr * 0.04));
        const std::size_t totalLen = blockLen + settleLen;

        std::vector<std::vector<float>> ref(2u, std::vector<float>(totalLen, minus18));
        auto io = ref;

        Parameters pA{};
        pA.input.inputTrimDb = 12.0f;
        pA.tone.presetLevelDb = 6.0f;
        pA.global.outputDb = -18.0f;

        Parameters pB{};
        pB.input.inputTrimDb = -12.0f;
        pB.tone.presetLevelDb = -6.0f;
        pB.global.outputDb = 18.0f;

        ProcessorCore core;
        core.prepare(ProcessSpec{sr, 512, 2});
        core.setParameters(pA, true);

        std::array<float*, 2> ptrs{io[0].data(), io[1].data()};
        core.process(ptrs.data(), 2, static_cast<int>(blockLen));

        core.setParameters(pB, false);
        int offset = static_cast<int>(blockLen);
        std::size_t patIdx = 0u;
        while (offset < static_cast<int>(totalLen))
        {
            const int n = std::min(variablePattern[patIdx % variablePattern.size()],
                                   static_cast<int>(totalLen) - offset);
            ++patIdx;
            ptrs = {io[0].data() + offset, io[1].data() + offset};
            core.setParameters(pB, false);
            core.process(ptrs.data(), 2, n);
            offset += n;
        }

        for (std::size_t ch = 0u; ch < 2u; ++ch)
        {
            const float err = maxAbsDiff(ref[ch], io[ch]);
            worstErr = std::max(worstErr, err);
            SUBTRIA_EXPECT(ctx, err <= 1.0e-6f);
        }
    }

    std::cout << std::scientific << std::setprecision(3)
              << "  three_way_gain_max_abs_err=" << worstErr << std::defaultfloat << "\n";
}

void test_blend_reopens_silently(TestContext& ctx)
{
    for (double sr : kSampleRates)
    {
        ProcessorCore core;
        core.prepare({sr, 128, 1});
        Parameters p;
        p.tone.drive = p.tone.blend = p.tone.harmonics = 1.0f;
        core.setParameters(p, true);
        std::vector<std::vector<float>> tone{makeSine(static_cast<std::size_t>(sr), sr, 300.0, 0.5f)};
        processInBlocks(core, tone, 128, p);
        p.tone.blend = 0.0f;
        std::vector<std::vector<float>> silence(1, std::vector<float>(static_cast<std::size_t>(sr)));
        processInBlocks(core, silence, 128, p);
        p.tone.blend = 1.0f;
        std::vector<std::vector<float>> reopen(1, std::vector<float>(1024));
        processInBlocks(core, reopen, 128, p);
        std::cout << "  blend_reopen_peak=" << peakLinear(reopen[0]) << "\n";
        SUBTRIA_EXPECT(ctx, peakLinear(reopen[0]) < 1.0e-6f);
    }
}

void checkEqReturnToFlat(TestContext& ctx, bool highPass)
{
    for (double sr : kSampleRates)
    {
        ProcessorCore core;
        core.prepare({sr, 128, 1});
        Parameters p;
        if (highPass)
        {
            p.global.globalEqEnabled = true;
            p.global.globalLowCutHz = 50.0f;
        }
        else
            p.tone.bassDb = 12.0f;
        core.setParameters(p, true);
        const int start = static_cast<int>(sr);
        auto samples = makeSine(static_cast<std::size_t>(start + 8192), sr, 41.0, 0.25f);
        const auto dry = samples;
        for (int offset = 0; offset < start; offset += 128)
        {
            auto* ptr = samples.data() + offset;
            core.process(&ptr, 1, std::min(128, start - offset));
        }
        p.tone.bassDb = 0.0f;
        p.global.globalLowCutHz = subtria::dsp::kDefaultGlobalLowCutHz;
        core.setParameters(p);
        float jump = 0.0f;
        for (int offset = start; offset < start + 8192; offset += 128)
        {
            auto* ptr = samples.data() + offset;
            core.process(&ptr, 1, 128);
            for (int i = 0; i < 128; ++i)
                jump = std::max(jump, std::abs(ptr[i] - ptr[i - 1]));
        }
        std::cout << (highPass ? "  hpf_off_max_delta=" : "  bass_flat_max_delta=") << jump << "\n";
        SUBTRIA_EXPECT(ctx, jump < 0.01f);
        SUBTRIA_EXPECT_NEAR(ctx, samples.back(), dry.back(), 1.0e-6f);
    }
}

} // namespace

int main()
{
    TestContext ctx;
    ctx.run("test_default_path_impulse_identity", test_default_path_impulse_identity);
    ctx.run("test_default_path_silence_identity", test_default_path_silence_identity);
    ctx.run("test_default_path_sine_minus18dbfs_identity", test_default_path_sine_minus18dbfs_identity);
    ctx.run("test_gain_trim_plus6_output_minus3", test_gain_trim_plus6_output_minus3);
    ctx.run("test_channel_isolation_mono_and_stereo", test_channel_isolation_mono_and_stereo);
    ctx.run("test_block_size_invariance_static_and_ramping", test_block_size_invariance_static_and_ramping);
    ctx.run("test_bypass_exact_identity_under_extreme_gain", test_bypass_exact_identity_under_extreme_gain);
    ctx.run("test_bypass_transition_smooth_no_click", test_bypass_transition_smooth_no_click);
    ctx.run("test_delay_line_alignment_zero_and_nonzero", test_delay_line_alignment_zero_and_nonzero);
    ctx.run("test_nan_inf_sanitization_and_recovery", test_nan_inf_sanitization_and_recovery);
    ctx.run("test_sample_rate_change_and_reset_recovery", test_sample_rate_change_and_reset_recovery);
    ctx.run("test_meter_post_trim_and_output_readings", test_meter_post_trim_and_output_readings);
    ctx.run("test_opposite_gain_transition_unity_invariance", test_opposite_gain_transition_unity_invariance);
    ctx.run("test_init_preset_neutral_identity", test_init_preset_neutral_identity);
    ctx.run("test_common_engine_preset_name_invariance", test_common_engine_preset_name_invariance);
    ctx.run("test_silk_touch_dynamics_and_harmonics", test_silk_touch_dynamics_and_harmonics);
    ctx.run("test_blend_zero_independence_and_low_end_phase_coherence", test_blend_zero_independence_and_low_end_phase_coherence);
    ctx.run("test_tone_eq_and_global_eq_response_and_flat_identity", test_tone_eq_and_global_eq_response_and_flat_identity);
    ctx.run("test_stage2a_silk_block_invariance_and_nan_recovery", test_stage2a_silk_block_invariance_and_nan_recovery);
    ctx.run("test_three_way_opposite_gain_transition_unity", test_three_way_opposite_gain_transition_unity);
    ctx.run("test_blend_reopens_silently", test_blend_reopens_silently);
    ctx.run("test_global_hpf_sweep_to_off", [](TestContext& t) { checkEqReturnToFlat(t, true); });
    ctx.run("test_bass_sweep_to_flat", [](TestContext& t) { checkEqReturnToFlat(t, false); });
    return ctx.finish("subtria_dsp_tests");
}
