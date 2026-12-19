#pragma once

#include <gUIkits/box.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace gUIkits::motion {

// Sample the platform preference on a requested frame. Keep an inactive
// screen asleep when the user changes a system setting.
inline void set_reduced_motion(Box& box, bool reduced) {
  auto media = box.media_environment();
  if (media.prefers_reduced_motion == reduced) return;
  media.prefers_reduced_motion = reduced;
  box.set_media_environment(media);
  if (reduced) {
    box.animations().clear();
    box.transitions().clear();
    box.invalidate();
  }
}

// Display timestamps are in seconds. Keep the animation clock independent
// from frame statistics, which discard samples when the display rate changes.
class FrameClock {
public:
  float tick(double timestamp) {
    if (!std::isfinite(timestamp)) {
      reset();
      return 0;
    }
    if (last_ && timestamp <= *last_) return 0;
    const double seconds = last_ ? timestamp - *last_ : 0;
    last_ = timestamp;
    return static_cast<float>(std::min(seconds, 0.1) * 1000);
  }

  void reset() { last_.reset(); }

private:
  std::optional<double> last_;
};

// Exact solution for a damped unit-mass spring. Frequencies are in radians/s,
// velocities in property units/s. Changing target preserves position and velocity.
struct Spring {
  double position = 0;
  double velocity = 0;

  void advance(double seconds, double target, double frequency = 22, double damping_ratio = 0.74) {
    if (!(seconds > 0 && frequency > 0 && damping_ratio >= 0) ||
        !std::isfinite(seconds) || !std::isfinite(target) ||
        !std::isfinite(frequency) || !std::isfinite(damping_ratio)) return;
    const double x = position - target;
    const double a = frequency * damping_ratio;
    const double d = frequency * frequency - a * a;
    double c, s;
    if (std::abs(d) < 1e-8) {
      c = std::exp(-a * seconds);
      s = c * seconds;
    } else if (d > 0) {
      const double b = std::sqrt(d);
      const double decay = std::exp(-a * seconds);
      c = decay * std::cos(b * seconds);
      s = decay * std::sin(b * seconds) / b;
    } else {
      const double b = std::sqrt(-d);
      const double slow = std::exp(-frequency * frequency / (a + b) * seconds);
      const double fast = std::exp(-(a + b) * seconds);
      c = (slow + fast) * 0.5;
      s = (slow - fast) / (2 * b);
    }
    position = target + x * c + (velocity + a * x) * s;
    velocity = velocity * c - (a * velocity + frequency * frequency * x) * s;
  }
};

// Reveal trailing actions without executing them. The caller chooses the
// gesture axis and keeps one instance for the currently active row.
class SwipeReveal {
public:
  explicit SwipeReveal(float width) : width_(std::isfinite(width) ? std::max(0.0f, width) : 0) {}

  float offset() const { return static_cast<float>(spring_.position); }
  bool open() const { return open_; }
  bool settling() const { return settling_; }

  void begin() {
    origin_ = offset();
    settling_ = false;
    spring_.velocity = 0;
  }

  void drag(float translation_x) {
    if (std::isfinite(translation_x))
      spring_.position = std::clamp(origin_ - translation_x, 0.0f, width_);
  }

  // Cancel settles back to the state before this drag. Report only a
  // newly opened row so hosts can issue one selection haptic.
  bool release(bool cancelled) {
    const bool was_open = open_;
    if (!cancelled) open_ = width_ > 0 && offset() >= width_ * .5f;
    settling_ = offset() != target();
    return !was_open && open_;
  }

  void close() {
    open_ = false;
    settling_ = offset() > 0;
  }

  bool advance(float ms, bool reduced) {
    if (!settling_) return false;
    spring_.advance(ms / 1000.0, target(), 32, 1);
    if (reduced || std::abs(offset() - target()) < .25f) {
      spring_ = {target(), 0};
      settling_ = false;
    }
    return true;
  }

private:
  float target() const { return open_ ? width_ : 0; }
  Spring spring_;
  float width_, origin_ = 0;
  bool open_ = false, settling_ = false;
};

// Sample vertical motion in logical pixels using gesture-relative input
// timestamps. A pause or a change of direction discards stale momentum.
class DragVelocity {
public:
  void reset(float y, float ms) {
    y_ = y;
    time_ = ms;
    speed_ = 0;
  }

  void move(float y, float ms) {
    const float elapsed = ms - time_;
    if (!(elapsed >= 0 && elapsed <= 80) || !std::isfinite(y)) {
      reset(y, ms);
      return;
    }
    if (elapsed == 0) return;
    const float sample = (y - y_) * 1000 / elapsed;
    const float weight = std::min(1.0f, elapsed / 32);
    speed_ = speed_ * sample > 0 ? speed_ + weight * (sample - speed_) : sample;
    time_ = ms;
    y_ = y;
  }

  float release(float ms) const {
    const float age = ms - time_;
    return age >= 0 && age <= 60 ? speed_ : 0;
  }

private:
  float y_ = 0, time_ = 0, speed_ = 0;
};

class Fling {
public:
  void start(float velocity) {
    speed_ = std::isfinite(velocity) && std::abs(velocity) >= 50
                 ? std::clamp(velocity, -8000.0f, 8000.0f) : 0;
  }
  void stop() { speed_ = 0; }
  bool running() const { return speed_ != 0; }

  // Integrate exponential drag in logical pixels. Contact with a scroll
  // boundary stops the clock immediately, including after content replacement.
  void advance(Element& viewport, float delta_ms) {
    advance(delta_ms, [&](float distance) {
      return viewport.scroll_by(0, distance) &&
             (distance > 0 ? viewport.scroll_y() < viewport.max_scroll_y() : viewport.scroll_y() > 0);
    });
  }

  // A custom canvas applies the signed distance and returns whether there
  // is room for another step in the same direction.
  template <class Scroll>
  void advance(float delta_ms, Scroll scroll) {
    if (!running() || !(delta_ms > 0) || !std::isfinite(delta_ms)) return;
    constexpr float friction = 5.5f;
    const float fraction = -std::expm1(-friction * delta_ms / 1000);
    const float distance = speed_ * fraction / friction;
    speed_ *= 1 - fraction;
    if (!scroll(distance) || std::abs(speed_) < 8) stop();
  }

private:
  float speed_ = 0;
};

// Short-lived presentation effects share the typed animation store, including
// cleanup when a widget is removed. An interrupted track starts at its current
// sample. The last keyframe returns to the underlying style.
inline bool play(Element& element, detail::StylePropertyId key, float duration_ms,
                 std::vector<AnimationValuePoint> points, EasingType easing = EasingType::EaseOut) {
  auto* box = element.owner_box_;
  const auto* property = detail::style_property_descriptor(key);
  if (!box || !property || box->media_environment().prefers_reduced_motion ||
      !(duration_ms > 0) || !std::isfinite(duration_ms) || points.empty()) return false;
  auto& animations = box->animations();
  const auto id = reinterpret_cast<std::uintptr_t>(&element);
  points.front().value = animations.get_float(id, *property, points.front().value, box->time());
  AnimationDef def;
  def.duration_ms = duration_ms;
  def.easing = easing;
  if (!animations.start_float(id, *property, points, def, box->time())) return false;
  element.mark_paint_dirty();
  return true;
}

// Animate the displacement from the old layout to the already committed
// position. No layout mutation is needed while the element moves.
inline void slide(Element& element, float dx, float dy, float duration_ms = 200) {
  const auto& style = *element.computed_style;
  if (dx != 0) play(element, detail::StylePropertyId::TransformX, duration_ms,
                    {{0, style.transform_x + dx}, {1, style.transform_x}});
  if (dy != 0) play(element, detail::StylePropertyId::TransformY, duration_ms,
                    {{0, style.transform_y + dy}, {1, style.transform_y}});
}

inline void enter(Element& element, float rise = 6, float duration_ms = 180) {
  const auto& style = *element.computed_style;
  slide(element, 0, rise, duration_ms);
  play(element, detail::StylePropertyId::Opacity, duration_ms,
       {{0, 0}, {1, style.opacity}});
}

inline void pulse(Element& element) {
  // Compress for 60 ms and bake a 300 ms spring return into the same track.
  const float scale = element.computed_style->transform_scale;
  Spring spring{scale * 0.93, 0};
  std::vector<AnimationValuePoint> points{{0, scale}, {1.0f / 6, static_cast<float>(spring.position)}};
  for (int i = 1; i < 36; ++i) {
    spring.advance(1.0 / 120, scale, 29, 0.67);
    points.push_back({(60 + 300.0f * i / 36) / 360, static_cast<float>(spring.position)});
  }
  points.push_back({1, scale});
  play(element, detail::StylePropertyId::TransformScale, 360, std::move(points), EasingType::Linear);
}

inline void trigger(Element& element, Symbol attribute) {
  const auto* preset = element.attribute(attribute);
  if (!preset || !element.owner_box_ || !element.computed_style ||
      element.owner_box_->media_environment().prefers_reduced_motion) return;
  if (*preset == "pulse") pulse(element);
  else if (*preset == "rise") enter(element);
  else if (*preset == "fade") enter(element, 0);
}

} // namespace gUIkits::motion
