#include "dsp/ProcessorCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace subtria::dsp
{

void ProcessorCore::prepare(const ProcessSpec& spec)
{
    sampleRate_ = (std::isfinite(spec.sampleRate) && spec.sampleRate > 0.0)
                    ? spec.sampleRate
                    : 48000.0;
    maxBlockSize_ = std::max(1, spec.maxBlockSize);
    numChannels_ = std::clamp(spec.numChannels, 1, kMaxChannels);
    latencySamples_ = 0;

    inputGainSmoother_.prepare(sampleRate_, kGainSmoothTimeSeconds);
    outputGainSmoother_.prepare(sampleRate_, kGainSmoothTimeSeconds);
    bypassSmoother_.prepare(sampleRate_, kBypassSmoothTimeSeconds);

    const int delayCapacity = std::max(64, latencySamples_);
    for (auto& delay : dryDelay_)
    {
        delay.prepare(delayCapacity);
        delay.setDelaySamples(latencySamples_);
    }

    reset();
}

void ProcessorCore::reset() noexcept
{
    for (auto& delay : dryDelay_)
        delay.reset();

    inputMeter_.reset();
    outputMeter_.reset();

    inputGainSmoother_.setCurrentAndTarget(dbToLinear(targetParams_.inputTrimDb));
    outputGainSmoother_.setCurrentAndTarget(dbToLinear(targetParams_.outputDb));
    bypassSmoother_.setCurrentAndTarget(targetParams_.bypass ? 1.0f : 0.0f);
}

void ProcessorCore::setParameters(const Parameters& params, bool snap) noexcept
{
    targetParams_.inputTrimDb = sanitizeGainDb(params.inputTrimDb);
    targetParams_.outputDb = sanitizeGainDb(params.outputDb);
    targetParams_.bypass = params.bypass;

    const float targetInGain = dbToLinear(targetParams_.inputTrimDb);
    const float targetOutGain = dbToLinear(targetParams_.outputDb);
    const float targetBypass = targetParams_.bypass ? 1.0f : 0.0f;

    if (snap)
    {
        inputGainSmoother_.setCurrentAndTarget(targetInGain);
        outputGainSmoother_.setCurrentAndTarget(targetOutGain);
        bypassSmoother_.setCurrentAndTarget(targetBypass);
    }
    else
    {
        inputGainSmoother_.setTarget(targetInGain);
        outputGainSmoother_.setTarget(targetOutGain);
        bypassSmoother_.setTarget(targetBypass);
    }
}

void ProcessorCore::process(float* const* channels, int numChannels, int numSamples) noexcept
{
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0)
        return;

    const int activeChannels = std::min({numChannels, numChannels_, kMaxChannels});
    std::array<bool, static_cast<std::size_t>(kMaxChannels)> channelValid{};
    for (int ch = 0; ch < activeChannels; ++ch)
        channelValid[static_cast<std::size_t>(ch)] = (channels[ch] != nullptr);

    std::array<float, static_cast<std::size_t>(kMaxChannels)> blockPeakIn{};
    std::array<float, static_cast<std::size_t>(kMaxChannels)> blockPeakOut{};

    for (int n = 0; n < numSamples; ++n)
    {
        const float inputGain = inputGainSmoother_.next();
        const float outputGain = outputGainSmoother_.next();
        const float bypassMix = bypassSmoother_.next();

        for (int ch = 0; ch < activeChannels; ++ch)
        {
            const std::size_t idx = static_cast<std::size_t>(ch);
            if (!channelValid[idx])
                continue;

            const float x = sanitizeSample(channels[ch][n]);
            const float dry = dryDelay_[idx].processSample(x);
            const float trimmed = sanitizeSample(x * inputGain);

            const float inAbs = std::abs(trimmed);
            if (inAbs > blockPeakIn[idx])
                blockPeakIn[idx] = inAbs;

            const float wet = sanitizeSample(trimmed * outputGain);
            float y = 0.0f;
            if (bypassMix >= 1.0f)
                y = dry;
            else if (bypassMix <= 0.0f)
                y = wet;
            else
                y = wet + bypassMix * (dry - wet);

            y = sanitizeSample(y);

            const float outAbs = std::abs(y);
            if (outAbs > blockPeakOut[idx])
                blockPeakOut[idx] = outAbs;

            channels[ch][n] = y;
        }
    }

    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        const std::size_t idx = static_cast<std::size_t>(ch);
        if (ch < activeChannels && channelValid[idx])
        {
            inputMeter_.updateBlockPeak(ch, blockPeakIn[idx]);
            outputMeter_.updateBlockPeak(ch, blockPeakOut[idx]);
        }
        else
        {
            inputMeter_.updateBlockPeak(ch, 0.0f);
            outputMeter_.updateBlockPeak(ch, 0.0f);
        }
    }
}

} // namespace subtria::dsp
