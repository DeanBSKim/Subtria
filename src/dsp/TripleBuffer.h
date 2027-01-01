#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <type_traits>

namespace subtria::dsp
{

// Wait-free, zero-allocation single-producer / single-consumer triple buffer.
// Multiple non-audio producers must serialize publish() externally.
template <typename T>
class TripleBuffer
{
    static_assert(std::is_trivially_copyable_v<T>,
                  "TripleBuffer payload must be trivially copyable.");
    static_assert(std::atomic<std::uint8_t>::is_always_lock_free,
                  "Lock-free atomic<uint8_t> is required for real-time handoff.");

public:
    TripleBuffer() noexcept = default;

    void publish(const T& value) noexcept
    {
        slots_[writeIdx_] = value;
        const std::uint8_t packed = static_cast<std::uint8_t>((writeIdx_ & kIndexMask) | kDirtyBit);
        const std::uint8_t prev = sharedState_.exchange(packed, std::memory_order_acq_rel);
        writeIdx_ = static_cast<std::uint8_t>(prev & kIndexMask);
    }

    bool consumeIfUpdated(T& out) noexcept
    {
        if ((sharedState_.load(std::memory_order_relaxed) & kDirtyBit) == 0u)
            return false;

        const std::uint8_t prev = sharedState_.exchange(static_cast<std::uint8_t>(readIdx_ & kIndexMask),
                                                        std::memory_order_acq_rel);
        readIdx_ = static_cast<std::uint8_t>(prev & kIndexMask);
        out = slots_[readIdx_];
        return true;
    }

private:
    static constexpr std::uint8_t kIndexMask = 0x03u;
    static constexpr std::uint8_t kDirtyBit = 0x04u;

    std::array<T, 3> slots_{};
    std::uint8_t writeIdx_ = 0u;
    std::uint8_t readIdx_ = 1u;
    std::atomic<std::uint8_t> sharedState_{2u};
};

} // namespace subtria::dsp
