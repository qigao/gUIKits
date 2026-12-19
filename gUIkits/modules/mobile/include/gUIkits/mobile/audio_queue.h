#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace gUIkits::mobile {

// One mono S16 producer and one consumer. Neither endpoint waits or allocates.
// Counts are samples. A caller can retry the unwritten suffix or drop it.
template<std::size_t Capacity> class AudioQueue {
  static_assert(Capacity && (Capacity & (Capacity - 1)) == 0, "Power of two capacity");
  static_assert(std::atomic<std::size_t>::is_always_lock_free, "Realtime indices required");
public:
  std::size_t write(const std::int16_t *data, std::size_t count) {
    if (!data || !count) return 0;
    const auto end = end_.load(std::memory_order_relaxed);
    const auto used = end - begin_.load(std::memory_order_acquire);
    count = std::min(count, Capacity - used);
    const auto at = end % Capacity;
    const auto first = std::min(count, Capacity - at);
    std::memcpy(samples_.data() + at, data, first * sizeof(*data));
    std::memcpy(samples_.data(), data + first, (count - first) * sizeof(*data));
    end_.store(end + count, std::memory_order_release);
    return count;
  }

  std::size_t read(std::int16_t *data, std::size_t count) {
    if (!data || !count) return 0;
    const auto begin = begin_.load(std::memory_order_relaxed);
    count = std::min(count, end_.load(std::memory_order_acquire) - begin);
    const auto at = begin % Capacity;
    const auto first = std::min(count, Capacity - at);
    std::memcpy(data, samples_.data() + at, first * sizeof(*data));
    std::memcpy(data + first, samples_.data(), (count - first) * sizeof(*data));
    begin_.store(begin + count, std::memory_order_release);
    return count;
  }

private:
  std::array<std::int16_t, Capacity> samples_{};
  std::atomic<std::size_t> begin_{0}, end_{0};
};
} // namespace gUIkits::mobile
