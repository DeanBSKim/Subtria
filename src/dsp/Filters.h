#pragma once

#include "dsp/Parameters.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace subtria::dsp
{

// Double-precision transposed direct form II. At 0 dB keep the cancelling
// numerator and denominator so pending filter energy decays through a sweep.
// Replacing them with identity coefficients would truncate the tail abruptly.
class Biquad
{
public:
    void setIdentity() noexcept
    {
        reset();
        b0_ = 1.0;
        b1_ = 0.0;
        b2_ = 0.0;
        a1_ = 0.0;
        a2_ = 0.0;
    }

    void reset() noexcept
    {
        z1_ = 0.0;
        z2_ = 0.0;
    }

    void setLowShelf(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || !std::isfinite(gainDb))
        {
            setIdentity();
            return;
        }

        const double fc = std::clamp(freqHz, 10.0, 0.45 * sampleRate);
        const double safeQ = std::clamp(q, 0.1, 20.0);
        const double a = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi_v<double> * fc / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / (2.0 * safeQ);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(a) * alpha;

        const double b0 = a * ((a + 1.0) - (a - 1.0) * cosW0 + twoSqrtAAlpha);
        const double b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cosW0);
        const double b2 = a * ((a + 1.0) - (a - 1.0) * cosW0 - twoSqrtAAlpha);
        const double a0 = (a + 1.0) + (a - 1.0) * cosW0 + twoSqrtAAlpha;
        const double a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cosW0);
        const double a2 = (a + 1.0) + (a - 1.0) * cosW0 - twoSqrtAAlpha;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    void setHighShelf(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || !std::isfinite(gainDb))
        {
            setIdentity();
            return;
        }

        const double fc = std::clamp(freqHz, 10.0, 0.45 * sampleRate);
        const double safeQ = std::clamp(q, 0.1, 20.0);
        const double a = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi_v<double> * fc / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / (2.0 * safeQ);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(a) * alpha;

        const double b0 = a * ((a + 1.0) + (a - 1.0) * cosW0 + twoSqrtAAlpha);
        const double b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosW0);
        const double b2 = a * ((a + 1.0) + (a - 1.0) * cosW0 - twoSqrtAAlpha);
        const double a0 = (a + 1.0) - (a - 1.0) * cosW0 + twoSqrtAAlpha;
        const double a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosW0);
        const double a2 = (a + 1.0) - (a - 1.0) * cosW0 - twoSqrtAAlpha;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    void setPeaking(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || !std::isfinite(gainDb))
        {
            setIdentity();
            return;
        }

        const double fc = std::clamp(freqHz, 10.0, 0.45 * sampleRate);
        const double safeQ = std::clamp(q, 0.1, 20.0);
        const double a = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi_v<double> * fc / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / (2.0 * safeQ);

        const double b0 = 1.0 + alpha * a;
        const double b1 = -2.0 * cosW0;
        const double b2 = 1.0 - alpha * a;
        const double a0 = 1.0 + alpha / a;
        const double a1 = -2.0 * cosW0;
        const double a2 = 1.0 - alpha / a;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    void setHighPass(double sampleRate, double freqHz, double q) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || !std::isfinite(freqHz)
            || freqHz <= 0.0)
        {
            setIdentity();
            return;
        }

        const double fc = std::clamp(freqHz, 10.0, 0.45 * sampleRate);
        const double safeQ = std::clamp(q, 0.1, 20.0);
        const double w0 = 2.0 * std::numbers::pi_v<double> * fc / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / (2.0 * safeQ);

        const double b0 = (1.0 + cosW0) * 0.5;
        const double b1 = -(1.0 + cosW0);
        const double b2 = (1.0 + cosW0) * 0.5;
        const double a0 = 1.0 + alpha;
        const double a1 = -2.0 * cosW0;
        const double a2 = 1.0 - alpha;
        normalize(b0, b1, b2, a0, a1, a2);
    }

    double processSample(double x) noexcept
    {
        if (!std::isfinite(x))
        {
            reset();
            return 0.0;
        }

        const double y = b0_ * x + z1_;
        double nextZ1 = b1_ * x - a1_ * y + z2_;
        double nextZ2 = b2_ * x - a2_ * y;

        if (!std::isfinite(y) || !std::isfinite(nextZ1) || !std::isfinite(nextZ2))
        {
            reset();
            return 0.0;
        }

        constexpr double kTiny = std::numeric_limits<double>::min();
        if (std::abs(nextZ1) < kTiny)
            nextZ1 = 0.0;
        if (std::abs(nextZ2) < kTiny)
            nextZ2 = 0.0;

        z1_ = nextZ1;
        z2_ = nextZ2;
        return y;
    }

private:
    void normalize(double b0, double b1, double b2, double a0, double a1, double a2) noexcept
    {
        if (!std::isfinite(a0) || std::abs(a0) < 1.0e-18)
        {
            setIdentity();
            return;
        }

        const double invA0 = 1.0 / a0;
        b0_ = b0 * invA0;
        b1_ = b1 * invA0;
        b2_ = b2 * invA0;
        a1_ = a1 * invA0;
        a2_ = a2 * invA0;

        if (!std::isfinite(b0_) || !std::isfinite(b1_) || !std::isfinite(b2_)
            || !std::isfinite(a1_) || !std::isfinite(a2_))
        {
            setIdentity();
        }
    }

    double b0_ = 1.0;
    double b1_ = 0.0;
    double b2_ = 0.0;
    double a1_ = 0.0;
    double a2_ = 0.0;
    double z1_ = 0.0;
    double z2_ = 0.0;
};

// Zavalishin TPT 1-pole low-pass filter for zero-latency complementary crossover splitting.
class OnePoleTpt
{
public:
    void setCutoff(double sampleRate, double cutoffHz) noexcept
    {
        if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || !std::isfinite(cutoffHz))
        {
            a_ = 0.0;
            return;
        }

        const double fc = std::clamp(cutoffHz, 1.0, 0.45 * sampleRate);
        const double g = std::tan(std::numbers::pi_v<double> * fc / sampleRate);
        a_ = g / (1.0 + g);
    }

    void reset() noexcept
    {
        s_ = 0.0;
    }

    double processLowPass(double x) noexcept
    {
        if (!std::isfinite(x))
        {
            reset();
            return 0.0;
        }

        const double v = (x - s_) * a_;
        const double y = v + s_;
        double nextState = y + v;

        if (!std::isfinite(y) || !std::isfinite(nextState))
        {
            reset();
            return 0.0;
        }

        if (std::abs(nextState) < std::numeric_limits<double>::min())
            nextState = 0.0;

        s_ = nextState;
        return y;
    }

private:
    double a_ = 0.0;
    double s_ = 0.0;
};

// Self-healing 1-pole attack/release envelope follower.
class EnvelopeFollower
{
public:
    void prepare(double sampleRate, double attackSeconds, double releaseSeconds) noexcept
    {
        const double sr = (std::isfinite(sampleRate) && sampleRate > 0.0) ? sampleRate : 48000.0;
        const double att = std::max(1.0e-5, attackSeconds);
        const double rel = std::max(1.0e-5, releaseSeconds);
        attackCoeff_ = std::exp(-1.0 / (sr * att));
        releaseCoeff_ = std::exp(-1.0 / (sr * rel));
    }

    void reset() noexcept
    {
        env_ = 0.0;
    }

    double processSample(double x) noexcept
    {
        if (!std::isfinite(x))
        {
            reset();
            return 0.0;
        }

        const double level = std::abs(x);
        const double coeff = (level > env_) ? attackCoeff_ : releaseCoeff_;
        env_ = coeff * env_ + (1.0 - coeff) * level;

        if (!std::isfinite(env_) || env_ < std::numeric_limits<double>::min())
            env_ = 0.0;

        return env_;
    }

private:
    double attackCoeff_ = 0.0;
    double releaseCoeff_ = 0.0;
    double env_ = 0.0;
};

} // namespace subtria::dsp
