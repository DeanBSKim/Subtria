#pragma once

#include "dsp/DelayLine.h"
#include "dsp/Meter.h"
#include "dsp/Parameters.h"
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
    double sampleRate_ = 48000.0;
    int maxBlockSize_ = 512;
    int numChannels_ = kMaxChannels;
    int latencySamples_ = 0;

    Parameters targetParams_{};
    SmoothedDbGain inputGainSmoother_;
    SmoothedDbGain outputGainSmoother_;
    SmoothedValue bypassSmoother_;
    std::array<DelayLine, static_cast<std::size_t>(kMaxChannels)> dryDelay_;
    Meter inputMeter_;
    Meter outputMeter_;
};

} // namespace subtria::dsp
