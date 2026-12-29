#pragma once

#include <algorithm>
#include <cstdint>

namespace gUIkits::mobile {

// Owned by the display thread. A scene and its drawable have independent
// lifetimes (the window can survive screen-off, or disappear first).
class Lifecycle {
public:
  enum class Phase { Inactive, Suspended, Background, Resuming, Active, Idle };
  struct Frame {
    float motion_ms;
    double elapsed_ms;
    bool resumed;
    bool waking;
  };

  Phase phase() const { return phase_; }
  bool running() const { return foreground_ && drawable_; }
  void resume() {
    if (foreground_) return;
    foreground_ = true;
    phase_ = drawable_ ? Phase::Resuming : Phase::Suspended;
  }
  void pause() {
    foreground_ = false;
    phase_ = Phase::Inactive;
  }
  void background() {
    foreground_ = false;
    phase_ = Phase::Background;
  }
  void surface(bool ready) {
    if (drawable_ == ready) return;
    drawable_ = ready;
    if (phase_ != Phase::Background)
      phase_ = ready ? (foreground_ ? Phase::Resuming : Phase::Inactive) : Phase::Suspended;
  }

  // The display timestamp also timestamps input. The elapsed clock must
  // include deep sleep for hosts with real-time deadlines.
  float since_display(std::int64_t display_ns) const {
    return running() && phase_ != Phase::Resuming
        ? float(std::max<std::int64_t>(0, display_ns - last_display_)) * 1e-6f : 0.f;
  }
  Frame begin_frame(std::int64_t display_ns, std::int64_t elapsed_ns) {
    if (!running()) return {};
    const bool resumed = phase_ == Phase::Resuming;
    const bool waking = resumed || phase_ == Phase::Idle;
    const auto motion = waking ? 0.f : std::min(100.f, since_display(display_ns));
    const auto elapsed = last_elapsed_ < 0 ? 0. : double(std::max<std::int64_t>(0, elapsed_ns - last_elapsed_)) * 1e-6;
    last_elapsed_ = elapsed_ns;
    last_display_ = display_ns;
    phase_ = Phase::Active;
    return {motion, elapsed, resumed, waking};
  }
  void idle() {
    if (phase_ == Phase::Active) phase_ = Phase::Idle;
  }

private:
  Phase phase_ = Phase::Inactive;
  bool foreground_ = false, drawable_ = false;
  std::int64_t last_display_ = 0, last_elapsed_ = -1;
};

} // namespace gUIkits::mobile
