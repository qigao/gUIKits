#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace gUIkits {

struct FrameStats {
  std::size_t samples = 0, over_budget = 0, gpu_samples = 0;
  std::size_t intervals = 0, missed_intervals = 0;
  double work_p95_ms = 0, work_p99_ms = 0, present_p95_ms = 0;
  double gpu_p95_ms = 0, gpu_p99_ms = 0;
};

// Owner-thread samples. Work includes CPU-side submission and any driver stalls.
// The present call can wait for vsync. Neither duration is GPU execution time.
class FrameTiming {
public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::size_t capacity = 180;

  static double interval(double display_hz, double configured = 0) noexcept {
    if (configured > 0 && std::isfinite(configured)) return configured;
    return 1.0 / (display_hz >= 1 && std::isfinite(display_hz) ? display_hz : 60.0);
  }

  static double remaining(double period, double elapsed) noexcept {
    return (std::max)(0.0, period - (std::max)(0.0, elapsed));
  }

  void record(double work_ms, double present_ms, double budget_ms) noexcept {
    if (!valid(work_ms) || !valid(present_ms) || !valid(budget_ms) || budget_ms == 0) return;
    work_[cursor_] = work_ms;
    present_[cursor_] = present_ms;
    late_[cursor_] = work_ms > budget_ms;
    cursor_ = (cursor_ + 1) % capacity;
    if (count_ < capacity) ++count_;
  }

  // Only sample adjacent requested callbacks. Estimates missed scheduling
  // opportunities, independent of compositor presentation or GPU execution.
  void record_cadence(double elapsed, double period) noexcept {
    if (!valid(elapsed) || !valid(period) || elapsed <= 0 || period <= 0) return;
    const double steps = std::round(elapsed / period);
    if (steps > 1000000) return;
    missed_[interval_cursor_] = steps > 1 ? static_cast<std::size_t>(steps) - 1 : 0;
    interval_cursor_ = (interval_cursor_ + 1) % capacity;
    if (interval_count_ < capacity) ++interval_count_;
  }

  void record_gpu(double ms) noexcept {
    if (!valid(ms)) return;
    gpu_[gpu_cursor_] = ms;
    gpu_cursor_ = (gpu_cursor_ + 1) % capacity;
    if (gpu_count_ < capacity) ++gpu_count_;
  }

  // Earlier gCanvas SDKs have no GPU timer. Leave gpu_samples at zero there.
  template<class Context>
  void collect_gpu(Context &context) noexcept {
    double ms = 0;
    if (poll(context, ms, 0)) record_gpu(ms);
  }

  template<class Present>
  void present(Clock::time_point start, double period, Present submit) {
    const auto before = Clock::now();
    submit();
    const auto after = Clock::now();
    using Ms = std::chrono::duration<double, std::milli>;
    record(Ms(before - start).count(), Ms(after - before).count(), period * 1000);
  }

  FrameStats stats() const {
    FrameStats result;
    result.samples = count_;
    result.gpu_samples = gpu_count_;
    result.intervals = interval_count_;
    for (std::size_t i = 0; i < interval_count_; ++i)
      result.missed_intervals += missed_[i];
    result.over_budget = std::count(late_.begin(), late_.begin() + count_, true);
    result.work_p95_ms = percentile(work_, count_, 95);
    result.work_p99_ms = percentile(work_, count_, 99);
    result.present_p95_ms = percentile(present_, count_, 95);
    result.gpu_p95_ms = percentile(gpu_, gpu_count_, 95);
    result.gpu_p99_ms = percentile(gpu_, gpu_count_, 99);
    return result;
  }

private:
  template<class Context>
  static auto poll(Context &context, double &ms, int) noexcept
      -> decltype(context.take_gpu_time_ms(ms)) {
    return context.take_gpu_time_ms(ms);
  }
  template<class Context>
  static bool poll(Context &, double &, long) noexcept { return false; }

  using Samples = std::array<double, capacity>;
  static bool valid(double ms) { return std::isfinite(ms) && ms >= 0; }
  static double percentile(Samples sorted, std::size_t n, unsigned percent) {
    if (!n) return 0;
    const auto index = (n * percent + 99) / 100 - 1;
    std::nth_element(sorted.begin(), sorted.begin() + index, sorted.begin() + n);
    return sorted[index];
  }
  Samples work_{}, present_{}, gpu_{};
  std::array<bool, capacity> late_{};
  std::array<std::size_t, capacity> missed_{};
  std::size_t interval_count_ = 0, interval_cursor_ = 0;
  std::size_t count_ = 0, cursor_ = 0, gpu_count_ = 0, gpu_cursor_ = 0;
};

} // namespace gUIkits
