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

    inputGainSmoother_.setCurrentAndTargetDb(static_cast<double>(targetParams_.inputTrimDb));
    outputGainSmoother_.setCurrentAndTargetDb(static_cast<double>(targetParams_.outputDb));
    bypassSmoother_.setCurrentAndTarget(targetParams_.bypass ? 1.0 : 0.0);
}

void ProcessorCore::setParameters(const Parameters& params, bool snap) noexcept
{
    targetParams_.inputTrimDb = sanitizeGainDb(params.inputTrimDb);
    targetParams_.outputDb = sanitizeGainDb(params.outputDb);
    targetParams_.bypass = params.bypass;

    const double targetInDb = static_cast<double>(targetParams_.inputTrimDb);
    const double targetOutDb = static_cast<double>(targetParams_.outputDb);
    const double targetBypass = targetParams_.bypass ? 1.0 : 0.0;

    if (snap)
    {
        inputGainSmoother_.setCurrentAndTargetDb(targetInDb);
        outputGainSmoother_.setCurrentAndTargetDb(targetOutDb);
        bypassSmoother_.setCurrentAndTarget(targetBypass);
    }
    else
    {
        inputGainSmoother_.setTargetDb(targetInDb);
        outputGainSmoother_.setTargetDb(targetOutDb);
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
        const double inputGain = inputGainSmoother_.nextLinear();
        const double outputGain = outputGainSmoother_.nextLinear();
        const double bypassMix = bypassSmoother_.next();

        for (int ch = 0; ch < activeChannels; ++ch)
        {
            const std::size_t idx = static_cast<std::size_t>(ch);
            if (!channelValid[idx])
                continue;

            const double x = static_cast<double>(sanitizeSample(channels[ch][n]));
            const double dry = static_cast<double>(dryDelay_[idx].processSample(static_cast<float>(x)));
            const double trimmed = sanitizeSampleDouble(x * inputGain);

            const float inAbs = static_cast<float>(std::abs(trimmed));
            if (inAbs > blockPeakIn[idx])
                blockPeakIn[idx] = inAbs;

            const double wet = sanitizeSampleDouble(trimmed * outputGain);
            double y = 0.0;
            if (bypassMix >= 1.0)
                y = dry;
            else if (bypassMix <= 0.0)
                y = wet;
            else
                y = wet + bypassMix * (dry - wet);

            const float yOut = sanitizeSample(static_cast<float>(y));

            const float outAbs = std::abs(yOut);
            if (outAbs > blockPeakOut[idx])
                blockPeakOut[idx] = outAbs;

            channels[ch][n] = yOut;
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
