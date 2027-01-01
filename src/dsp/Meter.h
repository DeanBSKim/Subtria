#pragma once

#include "dsp/Parameters.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace subtria::dsp
{

class Meter
{
    static_assert(std::atomic<float>::is_always_lock_free,
                  "Lock-free atomic<float> is required for real-time metering.");

public:
    Meter() noexcept
    {
        reset();
    }

    void reset() noexcept
    {
        for (std::size_t ch = 0u; ch < static_cast<std::size_t>(kMaxChannels); ++ch)
        {
            pendingPeak_[ch].store(0.0f, std::memory_order_relaxed);
            lastBlockPeak_[ch].store(0.0f, std::memory_order_relaxed);
        }
    }

    void updateBlockPeak(int channel, float blockPeak) noexcept
    {
        if (channel < 0 || channel >= kMaxChannels)
            return;

        const std::size_t idx = static_cast<std::size_t>(channel);
        const float safePeak = (std::isfinite(blockPeak) && blockPeak > 0.0f) ? blockPeak : 0.0f;

        lastBlockPeak_[idx].store(safePeak, std::memory_order_relaxed);

        float current = pendingPeak_[idx].load(std::memory_order_relaxed);
        while (safePeak > current
               && !pendingPeak_[idx].compare_exchange_weak(current,
                                                           safePeak,
                                                           std::memory_order_relaxed,
                                                           std::memory_order_relaxed))
        {
        }
    }

    float consumePeak(int channel) noexcept
    {
        if (channel < 0 || channel >= kMaxChannels)
            return 0.0f;

        return pendingPeak_[static_cast<std::size_t>(channel)].exchange(0.0f, std::memory_order_relaxed);
    }

    float peekLastBlockPeak(int channel) const noexcept
    {
        if (channel < 0 || channel >= kMaxChannels)
            return 0.0f;

        return lastBlockPeak_[static_cast<std::size_t>(channel)].load(std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, static_cast<std::size_t>(kMaxChannels)> pendingPeak_{};
    std::array<std::atomic<float>, static_cast<std::size_t>(kMaxChannels)> lastBlockPeak_{};
};

} // namespace subtria::dsp
