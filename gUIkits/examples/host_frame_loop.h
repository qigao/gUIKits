#ifndef GUIKITS_EXAMPLES_HOST_FRAME_LOOP_H
#define GUIKITS_EXAMPLES_HOST_FRAME_LOOP_H

#include <gUIkits/gcanvas_window_host.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace guikits_examples {

inline double clamp_frame_delta(
    double seconds,
    double max_seconds = gUIkits::GCanvasWindowHostConfig{}.max_frame_delta_seconds) {
  if (!std::isfinite(max_seconds) || max_seconds <= 0.0) {
    max_seconds = gUIkits::GCanvasWindowHostConfig{}.max_frame_delta_seconds;
  }
  if (!std::isfinite(seconds) || seconds <= 0.0) {
    return 0.0;
  }
  return (std::min)(seconds, max_seconds);
}

inline double elapsed_frame_delta(
    std::chrono::steady_clock::time_point previous,
    std::chrono::steady_clock::time_point now,
    double max_seconds = gUIkits::GCanvasWindowHostConfig{}.max_frame_delta_seconds) {
  return clamp_frame_delta(
      std::chrono::duration<double>(now - previous).count(), max_seconds);
}

template <typename BeforePump, typename AfterPump>
inline void run_host_frame_loop(
    gUIkits::GCanvasWindowHost &host, double max_delta_seconds,
    BeforePump &&before_pump, AfterPump &&after_pump,
    std::chrono::milliseconds frame_interval = std::chrono::milliseconds(16)) {
  using Clock = std::chrono::steady_clock;
  auto previous = Clock::now();
  while (host.application().state() != gUIkits::DesktopApplicationState::Shutdown) {
    const auto now = Clock::now();
    before_pump(now);
    const double delta = elapsed_frame_delta(previous, now, max_delta_seconds);
    const auto frame = host.pump_once(delta);
    if (!frame) {
      throw std::runtime_error(frame.error.message);
    }
    if (host.application().state() == gUIkits::DesktopApplicationState::Shutdown) {
      break;
    }
    after_pump();
    previous = now;
    std::this_thread::sleep_for(frame_interval);
  }
}

}  // namespace guikits_examples

#endif  // GUIKITS_EXAMPLES_HOST_FRAME_LOOP_H
