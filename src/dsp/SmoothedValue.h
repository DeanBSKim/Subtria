#pragma once

#include <algorithm>
#include <cmath>

namespace subtria::dsp
{

// Per-sample linear ramp smoother that preserves exact invariance across block sizes.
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

    void setCurrentAndTarget(float value) noexcept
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

    void setTarget(float newTarget) noexcept
    {
        if (!std::isfinite(newTarget))
            return;

        // Avoid restarting an active ramp or disturbing steady state on repeated block updates.
        if (newTarget == target_)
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

    float next() noexcept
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
        current_ = static_cast<float>(static_cast<double>(start_)
                                      + (static_cast<double>(target_) - static_cast<double>(start_)) * alpha);
        return current_;
    }

    float getCurrent() const noexcept { return current_; }
    float getTarget() const noexcept { return target_; }
    bool isSmoothing() const noexcept { return stepsRemaining_ > 0; }
    int getRampSamples() const noexcept { return rampSamples_; }

private:
    float start_ = 0.0f;
    float current_ = 0.0f;
    float target_ = 0.0f;
    int rampSamples_ = 0;
    int totalSteps_ = 0;
    int stepsRemaining_ = 0;
};

} // namespace subtria::dsp
