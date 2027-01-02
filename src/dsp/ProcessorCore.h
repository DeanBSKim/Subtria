#pragma once

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"
#include "dsp/Meter.h"
#include "dsp/Parameters.h"
#include "dsp/PreampStage.h"
#include "dsp/SmoothedValue.h"

#include <array>

namespace subtria::dsp
{

class ProcessorCore
{
public:
    void prepare(const ProcessSpec& spec);
    void reset() noexcept;
    void setParameters(const Parameters& params, bool snap = false) noexcept;
    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    int getLatencySamples() const noexcept { return latencySamples_; }
    double getSampleRate() const noexcept { return sampleRate_; }
    int getNumChannels() const noexcept { return numChannels_; }
    Parameters getParameters() const noexcept { return targetParams_; }

    float consumeInputPeakLinear(int channel) noexcept { return inputMeter_.consumePeak(channel); }
    float consumeOutputPeakLinear(int channel) noexcept { return outputMeter_.consumePeak(channel); }
    float peekInputPeakLinear(int channel) const noexcept { return inputMeter_.peekLastBlockPeak(channel); }
    float peekOutputPeakLinear(int channel) const noexcept { return outputMeter_.peekLastBlockPeak(channel); }

private:
    void updateToneEqCoeffs(double bassDb, double contourDb, double trebleDb,
                            double midFreqHz, double midQ) noexcept;
    void updateGlobalEqCoeffs(double lowCutHz, double lowFreqHz, double lowDb,
                              double highFreqHz, double highDb) noexcept;

    double sampleRate_ = 48000.0;
    int maxBlockSize_ = 512;
    int numChannels_ = kMaxChannels;
    int latencySamples_ = 0;

    Parameters targetParams_{};

    // Gain smoothers in dB domain so opposite-direction ramps preserve unity gain.
    SmoothedDbGain inputGainSmoother_;
    SmoothedDbGain presetLevelSmoother_;
    SmoothedDbGain outputGainSmoother_;

    // Preamp & Tone EQ smoothers
    SmoothedValue driveSmoother_;
    SmoothedValue blendSmoother_;
    SmoothedValue punchSmoother_;
    SmoothedValue harmonicsSmoother_;
    SmoothedValue touchSmoother_;
    SmoothedValue lowProtectHzSmoother_;
    SmoothedValue bassDbSmoother_;
    SmoothedValue contourDbSmoother_;
    SmoothedValue trebleDbSmoother_;
    SmoothedValue midFreqHzSmoother_;
    SmoothedValue midQSmoother_;

    // Global EQ & Bypass smoothers
    SmoothedValue globalEqMixSmoother_;
    SmoothedValue globalLowCutMixSmoother_;
    SmoothedValue globalLowCutHzSmoother_;
    SmoothedValue globalLowFreqHzSmoother_;
    SmoothedValue globalLowDbSmoother_;
    SmoothedValue globalHighFreqHzSmoother_;
    SmoothedValue globalHighDbSmoother_;
    SmoothedValue bypassSmoother_;

    std::array<PreampStage, static_cast<std::size_t>(kMaxChannels)> preamp_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> toneBass_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> toneContour_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> toneTreble_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> globalLowCut_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> globalLow_;
    std::array<Biquad, static_cast<std::size_t>(kMaxChannels)> globalHigh_;
    std::array<DelayLine, static_cast<std::size_t>(kMaxChannels)> dryDelay_;

    Meter inputMeter_;
    Meter outputMeter_;
};

} // namespace subtria::dsp
