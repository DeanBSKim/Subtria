#pragma once

#include "dsp/Parameters.h"

#include <algorithm>
#include <cmath>

namespace subtria::dsp
{

// Per-sample linear ramp smoother in double precision with exact block-size invariance.
class SmoothedValue
{
public:
    void prepare(double sampleRate, double rampSeconds) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0
            || !std::isfinite(rampSeconds) || rampSeconds <= 0.0)
        {
            rampSamples_ = 0;
            return;
        }

        const double rawSamples = std::clamp(sampleRate * rampSeconds, 0.0, 1.0e8);
        rampSamples_ = static_cast<int>(std::llround(rawSamples));
    }

    void setCurrentAndTarget(double value) noexcept
    {
        if (!std::isfinite(value))
            return;

        start_ = value;
        current_ = value;
        target_ = value;
        totalSteps_ = 0;
        stepsRemaining_ = 0;
    }

    void snapToTarget() noexcept
    {
        setCurrentAndTarget(target_);
    }

    void setTarget(double newTarget) noexcept
    {
        if (!std::isfinite(newTarget))
            return;

        // Avoid restarting an active ramp or disturbing steady state on repeated block updates.
        if (isExactEqual(newTarget, target_))
            return;

        if (rampSamples_ <= 0)
        {
            setCurrentAndTarget(newTarget);
            return;
        }

        start_ = current_;
        target_ = newTarget;
        totalSteps_ = rampSamples_;
        stepsRemaining_ = rampSamples_;
    }

    double next() noexcept
    {
        if (stepsRemaining_ <= 0)
            return target_;

        --stepsRemaining_;
        if (stepsRemaining_ == 0)
        {
            current_ = target_;
            return current_;
        }

        const double alpha = static_cast<double>(totalSteps_ - stepsRemaining_)
                           / static_cast<double>(totalSteps_);
        current_ = start_ + (target_ - start_) * alpha;
        return current_;
    }

    double getCurrent() const noexcept { return current_; }
    double getTarget() const noexcept { return target_; }
    bool isSmoothing() const noexcept { return stepsRemaining_ > 0; }
    int getRampSamples() const noexcept { return rampSamples_; }

private:
    double start_ = 0.0;
    double current_ = 0.0;
    double target_ = 0.0;
    int rampSamples_ = 0;
    int totalSteps_ = 0;
    int stepsRemaining_ = 0;
};

// Smooths gain directly in dB so opposite-direction ramps preserve exact unity gain.
// Caches the linear multiplier in steady state to avoid per-sample exp() calls.
class SmoothedDbGain
{
public:
    void prepare(double sampleRate, double rampSeconds) noexcept
    {
        dbSmoother_.prepare(sampleRate, rampSeconds);
    }

    void setCurrentAndTargetDb(double db) noexcept
    {
        if (!std::isfinite(db))
            return;

        dbSmoother_.setCurrentAndTarget(db);
        cachedLinear_ = dbToLinearDouble(db);
    }

    void snapToTarget() noexcept
    {
        dbSmoother_.snapToTarget();
        cachedLinear_ = dbToLinearDouble(dbSmoother_.getTarget());
    }

    void setTargetDb(double db) noexcept
    {
        if (!std::isfinite(db))
            return;

        dbSmoother_.setTarget(db);
        if (!dbSmoother_.isSmoothing())
            cachedLinear_ = dbToLinearDouble(dbSmoother_.getTarget());
    }

    double nextLinear() noexcept
    {
        if (!dbSmoother_.isSmoothing())
            return cachedLinear_;

        const double db = dbSmoother_.next();
        const double linear = dbToLinearDouble(db);
        if (!dbSmoother_.isSmoothing())
            cachedLinear_ = linear;
        return linear;
    }

    double getCurrentDb() const noexcept { return dbSmoother_.getCurrent(); }
    double getTargetDb() const noexcept { return dbSmoother_.getTarget(); }
    bool isSmoothing() const noexcept { return dbSmoother_.isSmoothing(); }

private:
    SmoothedValue dbSmoother_;
    double cachedLinear_ = 1.0;
};

} // namespace subtria::dsp
