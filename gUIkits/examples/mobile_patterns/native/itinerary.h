#pragma once
#include <gUIkits/interaction/swipe_reveal.h>
#include <array>

namespace gUIkits {
class Box;
class RenderCommandList;
}

namespace patterns {
struct BoardPalette;

// One row owns a drag. The handle reorders stops, the body can reveal an
// action, and completion follows the stop even when its time slot changes.
class ItineraryCard {
public:
  bool horizontal_drag() const { return row_x_ < 242; }
  bool open() const { return reveal_.open(); }
  void close() { reveal_.close(); }
  void begin(float x, float y);
  bool drag(float x, float dy, bool release);
  void cancel();
  void rotate(bool down);
  void paint(gUIkits::RenderCommandList &, gUIkits::Box &, const BoardPalette &, float height) const;

  template <class Settle>
  bool advance(float ms, bool snap, Settle settle) {
    for (int i = 0; i < 4; ++i) {
      float goal = 0;
      if (i > moving_ && i <= target_)
        goal = -row_height;
      if (i < moving_ && i >= target_)
        goal = row_height;
      settle(shifts_[i], goal);
    }
    return reveal_.advance(ms, snap);
  }
  bool settling() const { return reveal_.settling(); }

private:
  friend struct BoardTest;
  static constexpr float row_height = 55;
  std::array<int, 4> schedule_{0, 1, 2, 3};
  float displacement_ = 0;
  int moving_ = -1, target_ = -1;
  int revealed_row_ = -1;
  float row_x_ = 0;
  bool swiping_ = false;
  std::array<bool, 4> done_{};
  gUIkits::interaction::SwipeReveal reveal_{65};
  std::array<gUIkits::motion::Spring, 4> shifts_{};
};
} // namespace patterns
