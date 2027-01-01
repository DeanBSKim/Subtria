#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace subtria::dsp
{

inline constexpr int kMaxChannels = 2;
inline constexpr double kGainSmoothTimeSeconds = 0.010;
inline constexpr double kBypassSmoothTimeSeconds = 0.005;

inline constexpr float kMinGainDb = -24.0f;
inline constexpr float kMaxGainDb = 24.0f;
inline constexpr float kDefaultGainDb = 0.0f;
inline constexpr bool kDefaultBypass = false;

inline constexpr double kDbToLn = 0.11512925464970228420089957273422; // ln(10) / 20

inline constexpr const char* kInputTrimParamId = "input_trim_db";
inline constexpr const char* kOutputParamId = "output_db";
inline constexpr const char* kBypassParamId = "bypass";

struct ProcessSpec
{
    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    int numChannels = 2;
};

struct Parameters
{
    float inputTrimDb = kDefaultGainDb;
    float outputDb = kDefaultGainDb;
    bool bypass = kDefaultBypass;
};

// Finite exact comparison that avoids -Wfloat-equal under strict JUCE warning flags.
inline bool isExactEqual(double a, double b) noexcept
{
    return std::isfinite(a) && std::isfinite(b) && !(a < b) && !(b < a);
}

inline bool isExactEqual(float a, float b) noexcept
{
    return std::isfinite(a) && std::isfinite(b) && !(a < b) && !(b < a);
}

inline float sanitizeGainDb(float db) noexcept
{
    if (!std::isfinite(db))
        return kDefaultGainDb;

    return std::clamp(db, kMinGainDb, kMaxGainDb);
}

inline double dbToLinearDouble(double db) noexcept
{
    if (!std::isfinite(db))
        return 1.0;

    if (isExactEqual(db, 0.0))
        return 1.0;

    return std::exp(db * kDbToLn);
}

inline float dbToLinear(float db) noexcept
{
    return static_cast<float>(dbToLinearDouble(static_cast<double>(sanitizeGainDb(db))));
}

inline float linearToDb(float linear, float floorDb = -120.0f) noexcept
{
    if (!std::isfinite(linear) || linear <= 0.0f)
        return floorDb;

    return std::max(floorDb, static_cast<float>(20.0 * std::log10(static_cast<double>(linear))));
}

inline float sanitizeSample(float x) noexcept
{
    if (!std::isfinite(x))
        return 0.0f;

    const float mag = std::abs(x);
    if (mag > 0.0f && mag < std::numeric_limits<float>::min())
        return 0.0f;

    return x;
}

inline double sanitizeSampleDouble(double x) noexcept
{
    if (!std::isfinite(x))
        return 0.0;

    const double mag = std::abs(x);
    if (mag > 0.0 && mag < std::numeric_limits<double>::min())
        return 0.0;

    return x;
}

} // namespace subtria::dsp
