#pragma once

#include <gUIkits/frame_timing.h>
#include <limits>

namespace gUIkits::detail {

// Owner-thread policy shared by the native loop and explicitly stepped hosts.
// A slot is consumed only by paint. A late frame never creates a catch-up queue.
class AdaptiveFrameSchedule {
public:
  struct Decision {
    bool allow_paint;
    bool restored;
  };

  Decision advance(double elapsed, double period, bool minimized) {
    const bool restored = minimized_ && !minimized;
    minimized_ = minimized;
    since_paint_ += elapsed;
    return {!minimized && (restored || since_paint_ + 1e-9 >= period), restored};
  }

  void painted() { since_paint_ = 0; }
  bool minimized() const { return minimized_; }

  // Negative means wait indefinitely. Include time spent in the preceding
  // frame (including a blocking present) when computing the remaining sleep.
  static double wait_seconds(double period, double spent, bool visual_work,
                             bool minimized, double idle_interval) {
    if (visual_work && !minimized) return FrameTiming::remaining(period, spent);
    if (idle_interval > 0) return FrameTiming::remaining(idle_interval, spent);
    return -1;
  }

private:
  double since_paint_ = std::numeric_limits<double>::infinity();
  bool minimized_ = false;
};

} // namespace gUIkits::detail
