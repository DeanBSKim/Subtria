#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace subtria::dsp
{

class DelayLine
{
public:
    void prepare(int maxDelaySamples)
    {
        maxDelaySamples_ = std::max(0, maxDelaySamples);
        const std::size_t minCapacity = std::max<std::size_t>(16u, static_cast<std::size_t>(maxDelaySamples_) + 1u);

        std::size_t capacity = 1u;
        while (capacity < minCapacity)
            capacity <<= 1u;

        buffer_.assign(capacity, 0.0f);
        mask_ = capacity - 1u;
        writeIndex_ = 0u;
        delaySamples_ = std::clamp(delaySamples_, 0, maxDelaySamples_);
    }

    void setDelaySamples(int delaySamples) noexcept
    {
        delaySamples_ = std::clamp(delaySamples, 0, maxDelaySamples_);
    }

    void reset() noexcept
    {
        std::fill(buffer_.begin(), buffer_.end(), 0.0f);
        writeIndex_ = 0u;
    }

    float processSample(float input) noexcept
    {
        if (delaySamples_ == 0 || buffer_.empty())
            return input;

        const std::size_t readIndex = (writeIndex_ - static_cast<std::size_t>(delaySamples_)) & mask_;
        const float delayed = buffer_[readIndex];
        buffer_[writeIndex_] = input;
        writeIndex_ = (writeIndex_ + 1u) & mask_;
        return delayed;
    }

    int getDelaySamples() const noexcept { return delaySamples_; }
    int getMaxDelaySamples() const noexcept { return maxDelaySamples_; }

private:
    std::vector<float> buffer_;
    std::size_t mask_ = 0u;
    std::size_t writeIndex_ = 0u;
    int maxDelaySamples_ = 0;
    int delaySamples_ = 0;
};

} // namespace subtria::dsp
