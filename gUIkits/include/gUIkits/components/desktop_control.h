#pragma once

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>

namespace gUIkits {

// A moving pointer can cross several rows before settling. Delay only the
// highlight, never hit testing, selection, or wheel input. O(1) state per list.
class RowHoverDelay {
public:
  explicit RowHoverDelay(float delay_ms = 0) : delay_ms_(delay_ms) {}
  void set_delay(float ms) { delay_ms_ = ms; }
  bool pending() const { return row_ >= 0; }
  void cancel() { row_ = -1; }

  bool defer(int row, int painted) {
    if (delay_ms_ <= 0 || row < 0 || row == painted) {
      cancel();
      return false;
    }
    if (row_ != row) {
      row_ = row;
      remaining_ = delay_ms_;
      first_tick_ = true;
    }
    return true;
  }

  int advance(float delta_ms) {
    // The first delta can include a long idle period preceding the event.
    if (first_tick_) {
      first_tick_ = false;
      return -1;
    }
    if (!pending() || (remaining_ -= delta_ms) > 0) return -1;
    const int row = row_;
    cancel();
    return row;
  }

private:
  float delay_ms_, remaining_ = 0;
  int row_ = -1;
  bool first_tick_ = false;
};

// Static controls draw within their host clip and schedule paints on change.
class GUIKITS_API DesktopControl : public Widget {
public:
  bool needs_frame_update(const Element&) const override { return false; }

protected:
  void repaint();
  // Only for opaque, fully exposed rows that translate as a unit.
  void repaint_scroll(float dy, float fixed_right);
  void repaint(float x, float y, float width, float height);
};

} // namespace gUIkits
