#pragma once

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#include <gUIkits/frame_timing.h>
#include "../lifecycle.h"
#include <algorithm>

namespace gUIkits::mobile {

// Read the screen of this scene, including external displays. The system decides cadence.
inline void configure_display_link(CADisplayLink *link, UIView *view) {
  const auto process = NSProcessInfo.processInfo;
  float peak = view.window.screen.maximumFramesPerSecond;
  if (peak < 1) peak = 60;
  if (process.thermalState >= NSProcessInfoThermalStateSerious || process.lowPowerModeEnabled)
    peak = std::min(peak, 15.0f);
  link.preferredFrameRateRange = CAFrameRateRangeMake(std::min(30.0f, peak), peak, peak);
}

inline double frame_period(CADisplayLink *link) {
  const double period = link.targetTimestamp - link.timestamp;
  return period > 0 ? period : FrameTiming::interval(link.preferredFrameRateRange.preferred);
}

// Ignore idle time, timer wakeups, scene restarts and changes of display mode.
struct DisplayCadence {
  double last = 0;
  double period = 0;
  bool adjacent = false;

  Lifecycle scene;
  bool resumed = false;

  void request() {
    scene.surface(true);
    scene.resume();
    adjacent = last > 0 && CACurrentMediaTime() - last < 1.5 * period;
  }

  void suspend() {
    scene.pause();
    scene.surface(false);
    last = period = 0;
    adjacent = false;
  }

  double tick(CADisplayLink *link, FrameTiming &timing) {
    // These scenes use display cadence only, with no wall-clock deadlines.
    const auto stamp = static_cast<std::int64_t>(link.timestamp * 1e9);
    resumed = scene.begin_frame(stamp, stamp).resumed;
    const double current = frame_period(link);
    if (!resumed && adjacent && std::abs(current - period) < 0.0005)
      timing.record_cadence(link.timestamp - last, current);
    last = link.timestamp;
    period = current;
    adjacent = false;
    return current;
  }
};

inline void report_frames(const FrameTiming &timing) {
  if (![NSUserDefaults.standardUserDefaults boolForKey:@"gUIkitsFrames"]) return;
  const auto s = timing.stats();
  NSLog(@"frames=%zu overBudget=%zu intervals=%zu missed=%zu workP95=%.3f workP99=%.3f presentP95=%.3f gpuSamples=%zu gpuP95=%.3f gpuP99=%.3f ms",
        s.samples, s.over_budget, s.intervals, s.missed_intervals, s.work_p95_ms, s.work_p99_ms, s.present_p95_ms,
        s.gpu_samples, s.gpu_p95_ms, s.gpu_p99_ms);
}

} // namespace gUIkits::mobile
