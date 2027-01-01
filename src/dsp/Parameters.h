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

inline float sanitizeGainDb(float db) noexcept
{
    if (!std::isfinite(db))
        return kDefaultGainDb;

    return std::clamp(db, kMinGainDb, kMaxGainDb);
}

inline float dbToLinear(float db) noexcept
{
    const float safeDb = sanitizeGainDb(db);
    if (safeDb == 0.0f)
        return 1.0f;

    return static_cast<float>(std::pow(10.0, static_cast<double>(safeDb) * 0.05));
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

    if (x != 0.0f && std::abs(x) < std::numeric_limits<float>::min())
        return 0.0f;

    return x;
}

} // namespace subtria::dsp
