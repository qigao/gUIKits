#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// A scrollable list commits a tap only on the original row. Once the
// gesture crosses the threshold it stays a drag, even at a scroll limit.
class ListDrag {
public:
  void begin(int row, float y, float offset) {
    cancel();
    if (row < 0 || !std::isfinite(y) || !std::isfinite(offset)) return;
    row_ = row;
    start_ = y;
    offset_ = offset;
  }

  bool active() const { return row_ >= 0; }
  void cancel() { row_ = -1; dragging_ = false; }

  bool move(float y, float limit, float& offset) {
    if (!active()) return false;
    if (!std::isfinite(y) || !std::isfinite(limit)) {
      cancel();
      return false;
    }
    const float delta = start_ - y;
    if (std::abs(delta) >= 5) dragging_ = true;
    if (dragging_) offset = std::clamp(offset_ + delta, 0.0f, std::max(0.0f, limit));
    return dragging_;
  }

  bool release(int row, float y, float limit, float& offset) {
    move(y, limit, offset);
    const bool tap = active() && !dragging_ && row == row_;
    cancel();
    return tap;
  }

private:
  int row_ = -1;
  float start_ = 0, offset_ = 0;
  bool dragging_ = false;
};

} // namespace gUIkits::interaction
