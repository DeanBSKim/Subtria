#include "TestHelpers.h"
#include "dsp/DelayLine.h"
#include "dsp/Parameters.h"
#include "dsp/ProcessorCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <vector>

namespace
{

using subtria::dsp::DelayLine;
using subtria::dsp::Parameters;
using subtria::dsp::ProcessorCore;
using subtria::dsp::ProcessSpec;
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
                Parameters params{};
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
            Parameters params{};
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
            Parameters params{};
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
        core.setParameters(Parameters{0.0f, 0.0f, false}, true);

        const Parameters target{6.0f, -3.0f, false};
        core.setParameters(target, false);

        const std::size_t totalLen = static_cast<std::size_t>(sr * 0.25);
        std::vector<std::vector<float>> io(static_cast<std::size_t>(numChannels),
                                           makeSine(totalLen, sr, 1000.0, minus18));
        processInBlocks(core, io, 64, target);

        // Check steady-state peak after the 10 ms smoothing window (+ margin).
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

    // Mono impulse
    {
        ProcessorCore core;
        core.prepare(ProcessSpec{48000.0, 512, 1});
        Parameters params{0.0f, 0.0f, false};
        core.setParameters(params, true);
        std::vector<std::vector<float>> io{makeImpulse(kLen, kPos, 0.8f)};
        auto ref = io;
        processInBlocks(core, io, 64, params);
        SUBTRIA_EXPECT(ctx, maxAbsDiff(ref[0], io[0]) <= 1.0e-6f);
    }

    // Stereo L-only and R-only impulses
    for (int activeCh : {0, 1})
    {
        ProcessorCore core;
        core.prepare(ProcessSpec{48000.0, 512, 2});
        Parameters params{0.0f, 0.0f, false};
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

        // 1. Static parameters
        {
            const Parameters staticParams{3.5f, -2.25f, false};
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

            // Variable blocks + silence + reset/re-init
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

        // 2. Ramping parameters (tests SmoothedValue block-size invariance)
        {
            const Parameters initial{0.0f, 0.0f, false};
            const Parameters target{6.0f, -3.0f, false};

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
    Parameters bypassed{24.0f, 24.0f, true};
    core.setParameters(bypassed, true);

    std::vector<std::vector<float>> ref{
        makeSine(len, sr, 55.0, minus18),
        makeSine(len, sr, 1000.0, minus18)
    };
    auto io = ref;

    // Sweep trim & output wildly while bypassed; output must remain strictly identical to input.
    int offset = 0;
    std::array<float, 4> gains{-24.0f, 24.0f, 12.0f, -6.0f};
    std::size_t step = 0u;
    while (offset < static_cast<int>(len))
    {
        const int n = std::min(128, static_cast<int>(len) - offset);
        const float g = gains[step % gains.size()];
        ++step;
        core.setParameters(Parameters{g, -g, true}, false);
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

    // Unbypassing must restore configured gain (+6 / -3 => +3 dB net, -18 -> -15 dBFS).
    const Parameters active{6.0f, -3.0f, false};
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
    const std::size_t segLen = 2400u; // 50 ms per segment
    const std::size_t totalLen = segLen * 3u;

    std::vector<std::vector<float>> io{
        makeSine(totalLen, sr, 100.0, minus18),
        makeSine(totalLen, sr, 100.0, minus18)
    };
    auto rawRef = io;

    ProcessorCore core;
    core.prepare(ProcessSpec{sr, 512, 2});
    core.setParameters(Parameters{6.0f, 0.0f, false}, true);

    // Segment 0: Active (+6 dB), Segment 1: Bypassed (0 dB), Segment 2: Active (+6 dB)
    for (int offset = 0; offset < static_cast<int>(totalLen); offset += 64)
    {
        const int n = std::min(64, static_cast<int>(totalLen) - offset);
        const bool isBypassed = (offset >= static_cast<int>(segLen) && offset < static_cast<int>(segLen * 2u));
        core.setParameters(Parameters{6.0f, 0.0f, isBypassed}, false);
        std::array<float*, 2> ptrs{io[0].data() + offset, io[1].data() + offset};
        core.process(ptrs.data(), 2, n);
    }

    // Check max sample-to-sample delta stays bounded (no step discontinuity at boundaries).
    float maxDelta = 0.0f;
    for (std::size_t i = 1u; i < totalLen; ++i)
        maxDelta = std::max(maxDelta, std::abs(io[0][i] - io[0][i - 1u]));

    // For a 100 Hz sine at -12 dBFS (amplitude ~0.2512) at 48 kHz, steady-state max step is ~0.0033.
    // Even with a 5 ms crossfade (240 samples), step stays well below 0.01 (instant step would jump > 0.12).
    SUBTRIA_EXPECT(ctx, maxDelta < 0.01f);
    SUBTRIA_EXPECT(ctx, allFinite(io[0]));

    // Verify steady-state segments match expected levels.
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

    // Inject NaN/Inf parameters: must sanitize to safe defaults without poisoning smoothers.
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float pinf = std::numeric_limits<float>::infinity();
    const float ninf = -std::numeric_limits<float>::infinity();
    const float subnormal = std::numeric_limits<float>::denorm_min() * 4.0f;

    core.setParameters(Parameters{qnan, pinf, false}, true);
    const auto sanitized = core.getParameters();
    SUBTRIA_EXPECT(ctx, std::isfinite(sanitized.inputTrimDb) && sanitized.inputTrimDb == 0.0f);
    SUBTRIA_EXPECT(ctx, std::isfinite(sanitized.outputDb) && sanitized.outputDb == 0.0f);

    std::vector<std::vector<float>> dirty(2u, std::vector<float>(128u, 0.0f));
    dirty[0][0] = qnan;
    dirty[0][1] = pinf;
    dirty[0][2] = ninf;
    dirty[0][3] = subnormal;
    dirty[1][5] = -subnormal;
    dirty[1][6] = qnan;
    dirty[1][7] = pinf;

    processInBlocks(core, dirty, 64, Parameters{0.0f, 0.0f, false});
    SUBTRIA_EXPECT(ctx, allFinite(dirty[0]));
    SUBTRIA_EXPECT(ctx, allFinite(dirty[1]));
    SUBTRIA_EXPECT(ctx, dirty[0][0] == 0.0f && dirty[0][1] == 0.0f && dirty[0][2] == 0.0f);
    SUBTRIA_EXPECT(ctx, dirty[0][3] == 0.0f && dirty[1][5] == 0.0f);

    // Follow-up normal sine must recover identically.
    const float minus18 = dbToLinDouble(-18.0);
    std::vector<std::vector<float>> ref{
        makeSine(512u, sr, 220.0, minus18),
        makeSine(512u, sr, 330.0, minus18)
    };
    auto clean = ref;
    processInBlocks(core, clean, 64, Parameters{0.0f, 0.0f, false});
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
        core.setParameters(Parameters{24.0f, -24.0f, true}, false);
        core.setParameters(Parameters{-24.0f, 24.0f, false}, false);
        core.reset();

        const Parameters params{0.0f, 0.0f, false};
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
    const Parameters params{6.0f, -3.0f, false};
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

    // After consumePeak, pending peak should be cleared until the next block.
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

                // Fixed DC amplitude 10^(-18/20) matches STAGE1_REVIEW.md reproduction exactly.
                std::vector<std::vector<float>> ref(static_cast<std::size_t>(numChannels),
                                                    std::vector<float>(totalLen, minus18));
                auto io = ref;

                ProcessorCore core;
                core.prepare(ProcessSpec{sr, 512, numChannels});
                core.setParameters(Parameters{g, -g, false}, true);

                // First block steady state (+g, -g)
                std::vector<float*> ptrs(static_cast<std::size_t>(numChannels), nullptr);
                for (int ch = 0; ch < numChannels; ++ch)
                    ptrs[static_cast<std::size_t>(ch)] = io[static_cast<std::size_t>(ch)].data();
                core.process(ptrs.data(), numChannels, static_cast<int>(blockLen));

                // Flip simultaneously to (-g, +g) with smoothing active across variable block sizes.
                const Parameters flipped{-g, g, false};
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
    return ctx.finish("subtria_dsp_tests");
}
