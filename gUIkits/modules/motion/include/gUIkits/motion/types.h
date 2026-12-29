#pragma once

namespace gUIkits {

enum class EasingType {
  Linear,
  Ease,
  EaseIn,
  EaseOut,
  EaseInOut,
  CubicBezier,
};

enum class AnimationFillMode {
  None,
  Forwards,
  Backwards,
  Both,
};

enum class AnimationDirection {
  Normal,
  Reverse,
  Alternate,
  AlternateReverse,
};

enum class AnimationPlayState {
  Running,
  Paused,
};

} // namespace gUIkits
