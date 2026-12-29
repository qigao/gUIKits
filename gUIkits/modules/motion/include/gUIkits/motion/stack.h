#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::motion {

// Depth zero is the front card. The caller owns content, ordering and hit tests.
struct StackPlacement {
  float inset, top, opacity;
};

inline StackPlacement stack_placement(int depth, float expanded_top, float expansion,
                                      float inset, float step, float entry = 1, float lift = 0) {
  const float collapsed = 1 - std::clamp(expansion, 0.f, 1.f);
  const float alpha = std::clamp(entry, 0.f, 1.f);
  return {depth * inset * collapsed,
          expanded_top + (depth * step - expanded_top) * collapsed - lift * (1 - alpha) * (1 - alpha),
          alpha};
}

// A batch keeps wall time independently of paint. A hidden or sleeping host can
// advance directly to the latest item or expiry without replaying every frame.
class NotificationSequence {
public:
  struct Update {
    bool changed;
    bool animating;
  };

  NotificationSequence(float stagger_ms, float enter_ms, float lifetime_ms)
      : stagger_(stagger_ms), enter_(enter_ms), lifetime_(lifetime_ms) {}

  void start(int count, float elapsed_ms = 0) {
    total_ = std::max(count, 0);
    visible_ = std::min(1, total_);
    age_ = elapsed_ms;
    reduced_ = false;
  }
  void dismiss() { start(0); }
  int count() const { return visible_; }
  float next_delay(float idle, bool expanded) const {
    if (!total_) return idle;
    if (!expanded && lifetime_ > 0) idle = std::min(idle, lifetime_ - age_);
    if (visible_ < total_) idle = std::min(idle, visible_ * stagger_ - age_);
    return std::max(0.f, idle);
  }
  float progress(int index) const {
    if (index < 0 || index >= visible_) return 0;
    return reduced_ || enter_ <= 0 ? 1.f : std::clamp((age_ - index * stagger_) / enter_, 0.f, 1.f);
  }
  Update advance(float elapsed_ms, bool reduced, bool expanded) {
    if (!total_) return {};
    const int previous = visible_;
    const float before = progress(previous - 1);
    age_ += elapsed_ms;
    if (!expanded && lifetime_ > 0 && age_ >= lifetime_) {
      dismiss();
      return {true, false};
    }
    reduced_ |= reduced;
    while (visible_ < total_ && (reduced_ || age_ >= visible_ * stagger_)) ++visible_;
    const float after = progress(visible_ - 1);
    return {visible_ != previous || before != after, after < 1};
  }

private:
  float stagger_, enter_, lifetime_, age_ = 0;
  int total_ = 0, visible_ = 0;
  bool reduced_ = false;
};

} // namespace gUIkits::motion
