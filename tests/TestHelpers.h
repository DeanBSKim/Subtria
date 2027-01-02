#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace subtria::test
{

struct TestContext
{
    int testsRun = 0;
    int testsFailed = 0;
    int assertionsFailed = 0;
    bool currentTestFailed = false;
    std::string currentTestName;

    void beginTest(const std::string& name)
    {
        ++testsRun;
        currentTestName = name;
        currentTestFailed = false;
    }

    void recordFailure(const char* file, int line, const std::string& message)
    {
        ++assertionsFailed;
        if (!currentTestFailed)
        {
            currentTestFailed = true;
            ++testsFailed;
        }
        std::cerr << "[FAIL] " << currentTestName << " (" << file << ":" << line << "): "
                  << message << "\n";
    }

    template <typename Fn>
    void run(const std::string& name, Fn&& fn)
    {
        beginTest(name);
        fn(*this);
        if (!currentTestFailed)
            std::cout << "[PASS] " << name << "\n";
    }

    int finish(const std::string& suiteName) const
    {
        std::cout << "=== " << suiteName << ": "
                  << (testsRun - testsFailed) << "/" << testsRun << " passed";
        if (assertionsFailed > 0)
            std::cout << " (" << assertionsFailed << " failed assertions)";
        std::cout << " ===\n";
        return testsFailed == 0 ? 0 : 1;
    }
};

#define SUBTRIA_EXPECT(ctx, cond)                                                                 \
    do                                                                                            \
    {                                                                                             \
        if (!(cond))                                                                              \
            (ctx).recordFailure(__FILE__, __LINE__, "Condition failed: " #cond);                  \
    } while (false)

#define SUBTRIA_EXPECT_NEAR(ctx, actual, expected, tol)                                           \
    do                                                                                            \
    {                                                                                             \
        const double _subtria_a = static_cast<double>(actual);                                    \
        const double _subtria_e = static_cast<double>(expected);                                  \
        const double _subtria_t = static_cast<double>(tol);                                       \
        if (!std::isfinite(_subtria_a) || !std::isfinite(_subtria_e)                              \
            || std::abs(_subtria_a - _subtria_e) > _subtria_t)                                    \
        {                                                                                         \
            std::ostringstream _subtria_oss;                                                      \
            _subtria_oss << std::setprecision(9) << "Expected " << _subtria_e << " +/- "          \
                         << _subtria_t << ", got " << _subtria_a;                                 \
            (ctx).recordFailure(__FILE__, __LINE__, _subtria_oss.str());                          \
        }                                                                                         \
    } while (false)

inline std::vector<float> makeSine(std::size_t numSamples,
                                   double sampleRate,
                                   double freqHz,
                                   float peakLinear)
{
    std::vector<float> data(numSamples, 0.0f);
    const double twoPi = 2.0 * std::numbers::pi_v<double>;
    for (std::size_t i = 0u; i < numSamples; ++i)
    {
        const double phase = twoPi * freqHz * static_cast<double>(i) / sampleRate;
        data[i] = static_cast<float>(static_cast<double>(peakLinear) * std::sin(phase));
    }
    return data;
}

inline std::vector<float> makeImpulse(std::size_t numSamples, std::size_t index, float amplitude = 1.0f)
{
    std::vector<float> data(numSamples, 0.0f);
    if (index < numSamples)
        data[index] = amplitude;
    return data;
}

inline float peakLinear(const std::vector<float>& data,
                        std::size_t startIndex = 0u,
                        std::size_t endIndex = static_cast<std::size_t>(-1))
{
    const std::size_t end = std::min(endIndex, data.size());
    float peak = 0.0f;
    for (std::size_t i = startIndex; i < end; ++i)
        peak = std::max(peak, std::abs(data[i]));
    return peak;
}

inline float peakDb(const std::vector<float>& data,
                    std::size_t startIndex = 0u,
                    std::size_t endIndex = static_cast<std::size_t>(-1))
{
    const float p = peakLinear(data, startIndex, endIndex);
    if (!std::isfinite(p) || p <= 0.0f)
        return -120.0f;
    return static_cast<float>(20.0 * std::log10(static_cast<double>(p)));
}

inline float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    const std::size_t count = std::min(a.size(), b.size());
    float maxDiff = 0.0f;
    for (std::size_t i = 0u; i < count; ++i)
    {
        if (!std::isfinite(a[i]) || !std::isfinite(b[i]))
            return std::numeric_limits<float>::infinity();
        maxDiff = std::max(maxDiff, std::abs(a[i] - b[i]));
    }
    return maxDiff;
}

inline bool allFinite(const std::vector<float>& data)
{
    for (float x : data)
    {
        if (!std::isfinite(x))
            return false;
    }
    return true;
}

inline float dbToLinDouble(double db)
{
    return static_cast<float>(std::pow(10.0, db * 0.05));
}

} // namespace subtria::test
