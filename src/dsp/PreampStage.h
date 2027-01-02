#pragma once

#include "dsp/Filters.h"
#include "dsp/Parameters.h"

#include <algorithm>
#include <cmath>

namespace subtria::dsp
{

// Common parameterized bass preamp stage (zero preset-name branching).
// Combines dynamic Punch transient emphasis (works with Comp Off) and
// touch-responsive low-end-protected saturation + Blend.
class PreampStage
{
public:
    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (std::isfinite(sampleRate) && sampleRate > 0.0) ? sampleRate : 48000.0;
        envFast_.prepare(sampleRate_, 0.0015, 0.025);
        envSlow_.prepare(sampleRate_, 0.025, 0.140);
        envTouch_.prepare(sampleRate_, 0.003, 0.090);
        lowSplit_.setCutoff(sampleRate_, static_cast<double>(kDefaultLowProtectHz));
        dcBlocker_.setCutoff(sampleRate_, kDcBlockerHz);
        reset();
    }

    void reset() noexcept
    {
        envFast_.reset();
        envSlow_.reset();
        envTouch_.reset();
        lowSplit_.reset();
        dcBlocker_.reset();
    }

    void setLowProtectHz(double hz) noexcept
    {
        lowSplit_.setCutoff(sampleRate_, hz);
    }

    double processSample(double input,
                         double drive,
                         double blend,
                         double punch,
                         double harmonics,
                         double touch) noexcept
    {
        const double x = sanitizeSampleDouble(input);

        // 1. Dynamic Punch attack emphasis (independent of any compressor stage).
        const double eFast = envFast_.processSample(x);
        const double eSlow = envSlow_.processSample(x);
        double u = x;
        if (punch > 0.0)
        {
            const double transient = std::max(0.0, eFast - eSlow);
            const double ratio = transient / (eSlow + 1.0e-4);
            const double boostDb = punch * 6.0 * std::tanh(1.5 * ratio);
            u = sanitizeSampleDouble(x * dbToLinearDouble(boostDb));
        }

        // 2. Always advance crossover and touch detector so Blend sweeps from 0% never pop.
        const double low = lowSplit_.processLowPass(u);
        const double high = u - low;
        const double eTouch = envTouch_.processSample(u);

        // Exact Blend 0% guarantee: Drive/Harmonics/Touch have zero effect while Punch & EQ stay active.
        if (blend <= 0.0)
        {
            // Keep the hidden DC estimate decaying instead of replaying a frozen offset
            // when Blend is raised after a silent passage.
            dcBlocker_.processLowPass(0.0);
            return u;
        }

        const double baseDrive = 1.0 + 7.0 * std::clamp(drive, 0.0, 1.0);
        const double levelNorm = std::min(eTouch / kRefLevelMinus18, 4.0);
        const double touchFactor = 1.0 + std::clamp(touch, 0.0, 1.0) * 3.5 * levelNorm;
        const double effDrive = baseDrive * touchFactor;

        // Unity-slope biased waveshaper: f(0) = 0, f'(0) = 1 exact, smooth 2nd + 3rd harmonics.
        const double bias = std::clamp(harmonics, 0.0, 1.0) * 0.50;
        const double tanhBias = std::tanh(bias);
        const double invSlope = 1.0 / (1.0 - tanhBias * tanhBias);

        const double shaped = (std::tanh(effDrive * high + bias) - tanhBias) * invSlope;
        const double driven = shaped / effDrive;

        // DC-block only the nonlinear residual (driven - high) so small-signal low-end phase stays exact.
        const double nonlinearResidual = driven - high;
        const double residualDc = dcBlocker_.processLowPass(nonlinearResidual);
        const double drivenHigh = high + (nonlinearResidual - residualDc);

        const double clampedBlend = std::clamp(blend, 0.0, 1.0);
        const double out = low + (1.0 - clampedBlend) * high + clampedBlend * drivenHigh;
        return sanitizeSampleDouble(out);
    }

private:
    double sampleRate_ = 48000.0;
    EnvelopeFollower envFast_;
    EnvelopeFollower envSlow_;
    EnvelopeFollower envTouch_;
    OnePoleTpt lowSplit_;
    OnePoleTpt dcBlocker_;
};

} // namespace subtria::dsp
