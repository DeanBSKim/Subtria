#include "dsp/ProcessorCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace subtria::dsp
{

void ProcessorCore::updateToneEqCoeffs(double bassDb, double contourDb, double trebleDb,
                                         double midFreqHz, double midQ) noexcept
{
    for (std::size_t ch = 0u; ch < static_cast<std::size_t>(kMaxChannels); ++ch)
    {
        toneBass_[ch].setLowShelf(sampleRate_, kToneBassFreqHz, kShelfQ, bassDb);
        toneContour_[ch].setPeaking(sampleRate_, midFreqHz, midQ, contourDb);
        toneTreble_[ch].setHighShelf(sampleRate_, kToneTrebleFreqHz, kShelfQ, trebleDb);
    }
}

void ProcessorCore::updateGlobalEqCoeffs(double lowCutHz, double lowFreqHz, double lowDb,
                                           double highFreqHz, double highDb) noexcept
{
    for (std::size_t ch = 0u; ch < static_cast<std::size_t>(kMaxChannels); ++ch)
    {
        globalLowCut_[ch].setHighPass(sampleRate_, lowCutHz, kHighPassQ);
        globalLow_[ch].setPeaking(sampleRate_, lowFreqHz, kGlobalLowQ, lowDb);
        globalHigh_[ch].setHighShelf(sampleRate_, highFreqHz, kShelfQ, highDb);
    }
}

void ProcessorCore::prepare(const ProcessSpec& spec)
{
    sampleRate_ = (std::isfinite(spec.sampleRate) && spec.sampleRate > 0.0)
                    ? spec.sampleRate
                    : 48000.0;
    maxBlockSize_ = std::max(1, spec.maxBlockSize);
    numChannels_ = std::clamp(spec.numChannels, 1, kMaxChannels);
    latencySamples_ = 0;

    inputGainSmoother_.prepare(sampleRate_, kGainSmoothTimeSeconds);
    presetLevelSmoother_.prepare(sampleRate_, kGainSmoothTimeSeconds);
    outputGainSmoother_.prepare(sampleRate_, kGainSmoothTimeSeconds);

    driveSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    blendSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    punchSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    harmonicsSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    touchSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    lowProtectHzSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    bassDbSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    contourDbSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    trebleDbSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    midFreqHzSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    midQSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);

    globalEqMixSmoother_.prepare(sampleRate_, kToggleSmoothTimeSeconds);
    globalLowCutMixSmoother_.prepare(sampleRate_, kToggleSmoothTimeSeconds);
    globalLowCutHzSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    globalLowFreqHzSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    globalLowDbSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    globalHighFreqHzSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);
    globalHighDbSmoother_.prepare(sampleRate_, kParamSmoothTimeSeconds);

    bypassSmoother_.prepare(sampleRate_, kBypassSmoothTimeSeconds);

    for (auto& p : preamp_)
        p.prepare(sampleRate_);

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
    for (auto& p : preamp_)
        p.reset();
    for (auto& f : toneBass_)
        f.reset();
    for (auto& f : toneContour_)
        f.reset();
    for (auto& f : toneTreble_)
        f.reset();
    for (auto& f : globalLowCut_)
        f.reset();
    for (auto& f : globalLow_)
        f.reset();
    for (auto& f : globalHigh_)
        f.reset();

    inputMeter_.reset();
    outputMeter_.reset();

    setParameters(targetParams_, true);
}

void ProcessorCore::setParameters(const Parameters& params, bool snap) noexcept
{
    targetParams_ = sanitizeParameters(params);

    const auto& in = targetParams_.input;
    const auto& t = targetParams_.tone;
    const auto& g = targetParams_.global;
    const auto& inst = targetParams_.instance;

    if (snap)
    {
        inputGainSmoother_.setCurrentAndTargetDb(static_cast<double>(in.inputTrimDb));
        presetLevelSmoother_.setCurrentAndTargetDb(static_cast<double>(t.presetLevelDb));
        outputGainSmoother_.setCurrentAndTargetDb(static_cast<double>(g.outputDb));

        driveSmoother_.setCurrentAndTarget(static_cast<double>(t.drive));
        blendSmoother_.setCurrentAndTarget(static_cast<double>(t.blend));
        punchSmoother_.setCurrentAndTarget(static_cast<double>(t.punch));
        harmonicsSmoother_.setCurrentAndTarget(static_cast<double>(t.harmonics));
        touchSmoother_.setCurrentAndTarget(static_cast<double>(t.touch));
        lowProtectHzSmoother_.setCurrentAndTarget(static_cast<double>(t.lowProtectHz));
        bassDbSmoother_.setCurrentAndTarget(static_cast<double>(t.bassDb));
        contourDbSmoother_.setCurrentAndTarget(static_cast<double>(t.contourDb));
        trebleDbSmoother_.setCurrentAndTarget(static_cast<double>(t.trebleDb));
        midFreqHzSmoother_.setCurrentAndTarget(static_cast<double>(t.midFreqHz));
        midQSmoother_.setCurrentAndTarget(static_cast<double>(t.midQ));

        globalEqMixSmoother_.setCurrentAndTarget(g.globalEqEnabled ? 1.0 : 0.0);
        globalLowCutMixSmoother_.setCurrentAndTarget(lowCutEnabled(g.globalLowCutHz) ? 1.0 : 0.0);
        globalLowCutHzSmoother_.setCurrentAndTarget(static_cast<double>(g.globalLowCutHz));
        globalLowFreqHzSmoother_.setCurrentAndTarget(static_cast<double>(g.globalLowFreqHz));
        globalLowDbSmoother_.setCurrentAndTarget(static_cast<double>(g.globalLowDb));
        globalHighFreqHzSmoother_.setCurrentAndTarget(static_cast<double>(g.globalHighFreqHz));
        globalHighDbSmoother_.setCurrentAndTarget(static_cast<double>(g.globalHighDb));

        bypassSmoother_.setCurrentAndTarget(inst.bypass ? 1.0 : 0.0);

        for (auto& p : preamp_)
            p.setLowProtectHz(static_cast<double>(t.lowProtectHz));

        updateToneEqCoeffs(static_cast<double>(t.bassDb),
                           static_cast<double>(t.contourDb),
                           static_cast<double>(t.trebleDb),
                           static_cast<double>(t.midFreqHz),
                           static_cast<double>(t.midQ));
        updateGlobalEqCoeffs(static_cast<double>(g.globalLowCutHz),
                             static_cast<double>(g.globalLowFreqHz),
                             static_cast<double>(g.globalLowDb),
                             static_cast<double>(g.globalHighFreqHz),
                             static_cast<double>(g.globalHighDb));
    }
    else
    {
        inputGainSmoother_.setTargetDb(static_cast<double>(in.inputTrimDb));
        presetLevelSmoother_.setTargetDb(static_cast<double>(t.presetLevelDb));
        outputGainSmoother_.setTargetDb(static_cast<double>(g.outputDb));

        driveSmoother_.setTarget(static_cast<double>(t.drive));
        blendSmoother_.setTarget(static_cast<double>(t.blend));
        punchSmoother_.setTarget(static_cast<double>(t.punch));
        harmonicsSmoother_.setTarget(static_cast<double>(t.harmonics));
        touchSmoother_.setTarget(static_cast<double>(t.touch));
        lowProtectHzSmoother_.setTarget(static_cast<double>(t.lowProtectHz));
        bassDbSmoother_.setTarget(static_cast<double>(t.bassDb));
        contourDbSmoother_.setTarget(static_cast<double>(t.contourDb));
        trebleDbSmoother_.setTarget(static_cast<double>(t.trebleDb));
        midFreqHzSmoother_.setTarget(static_cast<double>(t.midFreqHz));
        midQSmoother_.setTarget(static_cast<double>(t.midQ));

        globalEqMixSmoother_.setTarget(g.globalEqEnabled ? 1.0 : 0.0);
        globalLowCutMixSmoother_.setTarget(lowCutEnabled(g.globalLowCutHz) ? 1.0 : 0.0);
        globalLowCutHzSmoother_.setTarget(static_cast<double>(g.globalLowCutHz));
        globalLowFreqHzSmoother_.setTarget(static_cast<double>(g.globalLowFreqHz));
        globalLowDbSmoother_.setTarget(static_cast<double>(g.globalLowDb));
        globalHighFreqHzSmoother_.setTarget(static_cast<double>(g.globalHighFreqHz));
        globalHighDbSmoother_.setTarget(static_cast<double>(g.globalHighDb));

        bypassSmoother_.setTarget(inst.bypass ? 1.0 : 0.0);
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
        const double presetGain = presetLevelSmoother_.nextLinear();
        const double outputGain = outputGainSmoother_.nextLinear();

        const double drive = driveSmoother_.next();
        const double blend = blendSmoother_.next();
        const double punch = punchSmoother_.next();
        const double harmonics = harmonicsSmoother_.next();
        const double touch = touchSmoother_.next();

        const bool lowProtectMoving = lowProtectHzSmoother_.isSmoothing();
        const double lowProtectHz = lowProtectHzSmoother_.next();
        if (lowProtectMoving)
        {
            for (auto& p : preamp_)
                p.setLowProtectHz(lowProtectHz);
        }

        const bool toneEqMoving = bassDbSmoother_.isSmoothing()
                                  || contourDbSmoother_.isSmoothing()
                                  || trebleDbSmoother_.isSmoothing()
                                  || midFreqHzSmoother_.isSmoothing()
                                  || midQSmoother_.isSmoothing();
        const double bassDb = bassDbSmoother_.next();
        const double contourDb = contourDbSmoother_.next();
        const double trebleDb = trebleDbSmoother_.next();
        const double midFreqHz = midFreqHzSmoother_.next();
        const double midQ = midQSmoother_.next();
        if (toneEqMoving)
            updateToneEqCoeffs(bassDb, contourDb, trebleDb, midFreqHz, midQ);

        const double globalEqMix = globalEqMixSmoother_.next();
        const double lowCutMix = globalLowCutMixSmoother_.next();
        const bool globalEqMoving = globalLowCutHzSmoother_.isSmoothing()
                                    || globalLowFreqHzSmoother_.isSmoothing()
                                    || globalLowDbSmoother_.isSmoothing()
                                    || globalHighFreqHzSmoother_.isSmoothing()
                                    || globalHighDbSmoother_.isSmoothing();
        const double globalLowCutHz = globalLowCutHzSmoother_.next();
        const double globalLowFreqHz = globalLowFreqHzSmoother_.next();
        const double globalLowDb = globalLowDbSmoother_.next();
        const double globalHighFreqHz = globalHighFreqHzSmoother_.next();
        const double globalHighDb = globalHighDbSmoother_.next();
        if (globalEqMoving)
            updateGlobalEqCoeffs(globalLowCutHz, globalLowFreqHz, globalLowDb,
                                 globalHighFreqHz, globalHighDb);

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

            // Common signal chain: Preamp -> Tone EQ -> Preset Level -> Global EQ -> Master Output
            double s = preamp_[idx].processSample(trimmed, drive, blend, punch, harmonics, touch);
            s = toneBass_[idx].processSample(s);
            s = toneContour_[idx].processSample(s);
            s = toneTreble_[idx].processSample(s);
            s = sanitizeSampleDouble(s * presetGain);

            // Always tick Global EQ filters to prevent stale state pops when toggled on.
            // Fade the HPF independently at its Off detent. Switching a live
            // transposed biquad to identity would expose its old delay states.
            const double highPassed = globalLowCut_[idx].processSample(s);
            double gOut = globalLow_[idx].processSample(std::lerp(s, highPassed, lowCutMix));
            gOut = globalHigh_[idx].processSample(gOut);

            if (globalEqMix >= 1.0)
                s = gOut;
            else if (globalEqMix > 0.0)
                s = s + globalEqMix * (gOut - s);

            const double wet = sanitizeSampleDouble(s * outputGain);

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
