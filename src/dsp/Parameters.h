#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace subtria::dsp
{

inline constexpr int kMaxChannels = 2;
inline constexpr double kGainSmoothTimeSeconds = 0.010;
inline constexpr double kParamSmoothTimeSeconds = 0.010;
inline constexpr double kToggleSmoothTimeSeconds = 0.005;
inline constexpr double kBypassSmoothTimeSeconds = 0.005;

inline constexpr double kDbToLn = 0.11512925464970228420089957273422; // ln(10) / 20
inline constexpr double kRefLevelMinus18 = 0.12589254117941673;      // 10^(-18/20)

// Fixed shelving corner frequencies for Tone EQ
inline constexpr double kToneBassFreqHz = 80.0;
inline constexpr double kToneTrebleFreqHz = 3500.0;
inline constexpr double kShelfQ = 0.7071067811865476;
inline constexpr double kGlobalLowQ = 1.4;
inline constexpr double kHighPassQ = 0.7071067811865476;
inline constexpr double kDcBlockerHz = 5.0;

// Parameter ranges and defaults
inline constexpr float kMinGainDb = -24.0f;
inline constexpr float kMaxGainDb = 24.0f;
inline constexpr float kDefaultGainDb = 0.0f;

inline constexpr float kMinPresetLevelDb = -12.0f;
inline constexpr float kMaxPresetLevelDb = 12.0f;
inline constexpr float kDefaultPresetLevelDb = 0.0f;

inline constexpr float kMinUnit = 0.0f;
inline constexpr float kMaxUnit = 1.0f;
inline constexpr float kDefaultUnit = 0.0f;

inline constexpr float kMinLowProtectHz = 60.0f;
inline constexpr float kMaxLowProtectHz = 300.0f;
inline constexpr float kDefaultLowProtectHz = 140.0f;

inline constexpr float kMinEqDb = -12.0f;
inline constexpr float kMaxEqDb = 12.0f;
inline constexpr float kDefaultEqDb = 0.0f;

inline constexpr float kMinMidFreqHz = 150.0f;
inline constexpr float kMaxMidFreqHz = 2500.0f;
inline constexpr float kDefaultMidFreqHz = 500.0f;

inline constexpr float kMinMidQ = 0.4f;
inline constexpr float kMaxMidQ = 4.0f;
inline constexpr float kDefaultMidQ = 1.0f;

inline constexpr bool kDefaultGlobalEqEnabled = false;
inline constexpr float kMinGlobalLowCutHz = 20.0f;
inline constexpr float kMaxGlobalLowCutHz = 120.0f;
inline constexpr float kDefaultGlobalLowCutHz = 20.0f;

// Preserve the existing Off range of the continuous host parameter.
inline bool lowCutEnabled(float hz) noexcept { return hz > 20.5f; }

inline constexpr float kMinGlobalLowFreqHz = 40.0f;
inline constexpr float kMaxGlobalLowFreqHz = 250.0f;
inline constexpr float kDefaultGlobalLowFreqHz = 120.0f;

inline constexpr float kMinGlobalHighFreqHz = 1500.0f;
inline constexpr float kMaxGlobalHighFreqHz = 8000.0f;
inline constexpr float kDefaultGlobalHighFreqHz = 4000.0f;

inline constexpr bool kDefaultBypass = false;

// Stable parameter IDs (existing v1 IDs preserved verbatim)
inline constexpr const char* kInputTrimParamId = "input_trim_db";

inline constexpr const char* kPreampDriveParamId = "preamp_drive";
inline constexpr const char* kPreampBlendParamId = "preamp_blend";
inline constexpr const char* kPreampPunchParamId = "preamp_punch";
inline constexpr const char* kPreampHarmonicsParamId = "preamp_harmonics";
inline constexpr const char* kPreampTouchParamId = "preamp_touch";
inline constexpr const char* kPreampLowProtectHzParamId = "preamp_low_protect_hz";
inline constexpr const char* kEqBassDbParamId = "eq_bass_db";
inline constexpr const char* kEqContourDbParamId = "eq_contour_db";
inline constexpr const char* kEqTrebleDbParamId = "eq_treble_db";
inline constexpr const char* kEqMidFreqHzParamId = "eq_mid_freq_hz";
inline constexpr const char* kEqMidQParamId = "eq_mid_q";
inline constexpr const char* kPresetLevelDbParamId = "preset_level_db";

inline constexpr const char* kGlobalEqEnabledParamId = "global_eq_enabled";
inline constexpr const char* kGlobalLowCutHzParamId = "global_low_cut_hz";
inline constexpr const char* kGlobalEqLowFreqHzParamId = "global_eq_low_freq_hz";
inline constexpr const char* kGlobalEqLowDbParamId = "global_eq_low_db";
inline constexpr const char* kGlobalEqHighFreqHzParamId = "global_eq_high_freq_hz";
inline constexpr const char* kGlobalEqHighDbParamId = "global_eq_high_db";
inline constexpr const char* kOutputParamId = "output_db";

inline constexpr const char* kBypassParamId = "bypass";

struct ProcessSpec
{
    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    int numChannels = 2;
};

struct InputParameters
{
    float inputTrimDb = kDefaultGainDb;
};

// All neutral at default (= Init preset).
struct ToneParameters
{
    float drive = kDefaultUnit;
    float blend = kDefaultUnit;
    float punch = kDefaultUnit;
    float harmonics = kDefaultUnit;
    float touch = kDefaultUnit;
    float lowProtectHz = kDefaultLowProtectHz;
    float bassDb = kDefaultEqDb;
    float contourDb = kDefaultEqDb;
    float trebleDb = kDefaultEqDb;
    float midFreqHz = kDefaultMidFreqHz;
    float midQ = kDefaultMidQ;
    float presetLevelDb = kDefaultPresetLevelDb;
};

// Independent venue calibration and master output (kept across tone preset switches).
struct GlobalParameters
{
    bool globalEqEnabled = kDefaultGlobalEqEnabled;
    float globalLowCutHz = kDefaultGlobalLowCutHz;
    float globalLowFreqHz = kDefaultGlobalLowFreqHz;
    float globalLowDb = kDefaultEqDb;
    float globalHighFreqHz = kDefaultGlobalHighFreqHz;
    float globalHighDb = kDefaultEqDb;
    float outputDb = kDefaultGainDb;
};

struct InstanceParameters
{
    bool bypass = kDefaultBypass;
};

struct Parameters
{
    InputParameters input{};
    ToneParameters tone{};
    GlobalParameters global{};
    InstanceParameters instance{};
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

inline bool isValidInRange(double value, double minVal, double maxVal) noexcept
{
    return std::isfinite(value) && value >= minVal && value <= maxVal;
}

inline bool isValidGainDb(double db) noexcept
{
    return isValidInRange(db, static_cast<double>(kMinGainDb), static_cast<double>(kMaxGainDb));
}

inline float sanitizeRange(float value, float minVal, float maxVal, float fallback) noexcept
{
    if (!std::isfinite(value))
        return fallback;
    return std::clamp(value, minVal, maxVal);
}

inline float sanitizeGainDb(float db) noexcept
{
    return sanitizeRange(db, kMinGainDb, kMaxGainDb, kDefaultGainDb);
}

inline ToneParameters sanitizeToneParameters(const ToneParameters& t) noexcept
{
    ToneParameters out{};
    out.drive = sanitizeRange(t.drive, kMinUnit, kMaxUnit, kDefaultUnit);
    out.blend = sanitizeRange(t.blend, kMinUnit, kMaxUnit, kDefaultUnit);
    out.punch = sanitizeRange(t.punch, kMinUnit, kMaxUnit, kDefaultUnit);
    out.harmonics = sanitizeRange(t.harmonics, kMinUnit, kMaxUnit, kDefaultUnit);
    out.touch = sanitizeRange(t.touch, kMinUnit, kMaxUnit, kDefaultUnit);
    out.lowProtectHz = sanitizeRange(t.lowProtectHz, kMinLowProtectHz, kMaxLowProtectHz, kDefaultLowProtectHz);
    out.bassDb = sanitizeRange(t.bassDb, kMinEqDb, kMaxEqDb, kDefaultEqDb);
    out.contourDb = sanitizeRange(t.contourDb, kMinEqDb, kMaxEqDb, kDefaultEqDb);
    out.trebleDb = sanitizeRange(t.trebleDb, kMinEqDb, kMaxEqDb, kDefaultEqDb);
    out.midFreqHz = sanitizeRange(t.midFreqHz, kMinMidFreqHz, kMaxMidFreqHz, kDefaultMidFreqHz);
    out.midQ = sanitizeRange(t.midQ, kMinMidQ, kMaxMidQ, kDefaultMidQ);
    out.presetLevelDb = sanitizeRange(t.presetLevelDb, kMinPresetLevelDb, kMaxPresetLevelDb, kDefaultPresetLevelDb);
    return out;
}

inline GlobalParameters sanitizeGlobalParameters(const GlobalParameters& g) noexcept
{
    GlobalParameters out{};
    out.globalEqEnabled = g.globalEqEnabled;
    out.globalLowCutHz = sanitizeRange(g.globalLowCutHz, kMinGlobalLowCutHz, kMaxGlobalLowCutHz, kDefaultGlobalLowCutHz);
    out.globalLowFreqHz = sanitizeRange(g.globalLowFreqHz, kMinGlobalLowFreqHz, kMaxGlobalLowFreqHz, kDefaultGlobalLowFreqHz);
    out.globalLowDb = sanitizeRange(g.globalLowDb, kMinEqDb, kMaxEqDb, kDefaultEqDb);
    out.globalHighFreqHz = sanitizeRange(g.globalHighFreqHz, kMinGlobalHighFreqHz, kMaxGlobalHighFreqHz, kDefaultGlobalHighFreqHz);
    out.globalHighDb = sanitizeRange(g.globalHighDb, kMinEqDb, kMaxEqDb, kDefaultEqDb);
    out.outputDb = sanitizeGainDb(g.outputDb);
    return out;
}

inline Parameters sanitizeParameters(const Parameters& p) noexcept
{
    Parameters out{};
    out.input.inputTrimDb = sanitizeGainDb(p.input.inputTrimDb);
    out.tone = sanitizeToneParameters(p.tone);
    out.global = sanitizeGlobalParameters(p.global);
    out.instance.bypass = p.instance.bypass;
    return out;
}

// Updates ONLY the tone scope; input, global EQ, master output, and bypass are preserved.
inline void applyToneParameters(Parameters& dst, const ToneParameters& tone) noexcept
{
    dst.tone = sanitizeToneParameters(tone);
}

inline bool toneParametersNearEqual(const ToneParameters& a, const ToneParameters& b, float tol = 1.0e-4f) noexcept
{
    return std::abs(a.drive - b.drive) <= tol
        && std::abs(a.blend - b.blend) <= tol
        && std::abs(a.punch - b.punch) <= tol
        && std::abs(a.harmonics - b.harmonics) <= tol
        && std::abs(a.touch - b.touch) <= tol
        && std::abs(a.lowProtectHz - b.lowProtectHz) <= tol * 100.0f
        && std::abs(a.bassDb - b.bassDb) <= tol * 10.0f
        && std::abs(a.contourDb - b.contourDb) <= tol * 10.0f
        && std::abs(a.trebleDb - b.trebleDb) <= tol * 10.0f
        && std::abs(a.midFreqHz - b.midFreqHz) <= tol * 1000.0f
        && std::abs(a.midQ - b.midQ) <= tol * 10.0f
        && std::abs(a.presetLevelDb - b.presetLevelDb) <= tol * 10.0f;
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
