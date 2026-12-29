#pragma once

#include <gUIkits/motion/spring.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace gUIkits::interaction {

// The top route owns input until a back transition completes. Inspect previous()
// to paint the destination without mounting it or changing the current focus.
template <class Route>
class NavigationStack {
public:
  explicit NavigationStack(Route root) { routes_.push_back(std::move(root)); }

  std::size_t size() const { return routes_.size(); }
  const Route& current() const { return routes_.back(); }
  bool can_pop() const { return size() > 1; }
  const Route* previous() const { return can_pop() ? &routes_[size() - 2] : nullptr; }

  void push(Route route) {
    routes_.push_back(std::move(route));
    reset_back();
  }

  void replace(Route route) {
    routes_.back() = std::move(route);
    reset_back();
  }

  bool pop() {
    if (!can_pop()) return false;
    routes_.pop_back();
    reset_back();
    return true;
  }

  bool tracking() const { return phase_ == Phase::Tracking; }
  bool needs_frame() const { return phase_ == Phase::Returning || phase_ == Phase::Committing; }
  bool busy() const { return phase_ != Phase::Idle; }
  float progress() const { return static_cast<float>(spring_.position); }

  // Reuse the back compositor in reverse immediately after pushing a route.
  bool animate_entry() {
    if (!can_pop() || busy()) return false;
    spring_ = {1, 0};
    phase_ = Phase::Returning;
    return true;
  }

  bool begin_back() {
    if (!can_pop() || tracking() || phase_ == Phase::Committing) return false;
    phase_ = Phase::Tracking;
    spring_.velocity = 0;
    return true;
  }

  void update_back(float progress) {
    if (tracking() && std::isfinite(progress))
      spring_.position = std::clamp(progress, 0.0f, 1.0f);
  }

  bool release_back(bool commit) {
    if (!tracking()) return false;
    phase_ = commit ? Phase::Committing : Phase::Returning;
    return true;
  }

  // True exactly once when the destination becomes current. A suspended host
  // can finish a pending decision synchronously by passing reduced_motion.
  bool advance(double seconds, bool reduced_motion = false) {
    if (!needs_frame()) return false;
    const bool commit = phase_ == Phase::Committing;
    const double target = commit ? 1 : 0;
    if (!reduced_motion) {
      spring_.advance(seconds, target, 36, 1);
      if (std::abs(target - spring_.position) > 0.001) return false;
    }
    if (commit) return pop();
    reset_back();
    return false;
  }

private:
  enum class Phase { Idle, Tracking, Returning, Committing };
  void reset_back() {
    phase_ = Phase::Idle;
    spring_ = {};
  }

  std::vector<Route> routes_;
  Phase phase_ = Phase::Idle;
  motion::Spring spring_;
};

} // namespace gUIkits::interaction
