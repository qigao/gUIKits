#pragma once

#include <gUIkits/core/box.h>

namespace gUIkits::detail {

// Renderer, presentation adapters and white-box tests share the same stores.
// Application code drives runs through element inputs and style changes.
struct MotionAccess {
  static TransitionManager& transitions(Box& box) { return box.transitions_; }
  static AnimationManager& animations(Box& box) { return box.animations_; }
};

} // namespace gUIkits::detail
