#pragma once

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <chrono>

namespace gUIkits {
class GUIKITS_API Element;

class GUIKITS_API ToolbarGripWidget final : public Widget {
public:
  const char* type_name() const override { return "ToolbarGripWidget"; }
  bool wants_mouse_capture() const override { return pressed_; }
  bool needs_frame_update(const Element&) const override { return false; }

  void unbind();
  void emit_render_commands(const Element&, RenderCommandList&) override;
  bool handle_event(const Event&, Element&) override;

  std::function<void(float, float)> on_drag_start;
  std::function<void(float, float)> on_drag_move;
  std::function<void(float, float, bool)> on_drag_end;
  std::function<void()> on_double_click;
  std::function<bool(KeyCode, bool)> on_key;

private:
  bool pressed_ = false;
  bool dragging_ = false;
  bool has_last_click_ = false;
  bool double_click_armed_ = false;
  float origin_x_ = 0;
  float origin_y_ = 0;
  float last_click_x_ = 0;
  float last_click_y_ = 0;
  std::chrono::steady_clock::time_point last_click_{};
};

enum class ToolbarDock { Top, Bottom, Left, Right, Floating };

struct GUIKITS_API ToolbarPlacement {
  ToolbarDock dock = ToolbarDock::Top;
  ToolbarDock last_dock = ToolbarDock::Top;
  bool visible = true;
  bool own_row = false;
  float float_x = 36.0f;
  float float_y = 96.0f;
  // Context actions always return to their owner, even when adjacent groups also float.
  gUIkits::Element* home = nullptr;
  gUIkits::Element* slot = nullptr;
  float float_width = 0.0f;
  float float_height = 0.0f;

  void dock_back();
  void detach();
};

struct ToolbarDropTarget {
  ToolbarDock dock = ToolbarDock::Top;
  int index = -1;
  bool own_row = false;
  float float_x = 36.0f;
  float float_y = 96.0f;
  float preview_x = 0.0f;
  float preview_y = 0.0f;
  float preview_w = 0.0f;
  float preview_h = 0.0f;
};

struct GUIKITS_API ToolbarDrag {
  float grab_x = 0, grab_y = 0;
  float saved_x = 0, saved_y = 0;
  void begin(const Element& viewport, const Element& bar, const ToolbarPlacement&, float x, float y);
  void cancel(ToolbarPlacement&) const;
};

// The viewport and its dock hosts stay owned by the UI tree. Pointer coordinates
// are in render space. The returned preview rectangle is local to the viewport.
struct GUIKITS_API ToolbarDockLayout {
  Element& viewport;
  Element& top;
  Element& bottom;
  Element& left;
  Element& right;
  Element& floating;
  float top_inset = 0, bottom_inset = 0;

  Element& container(ToolbarDock) const;
  ToolbarDropTarget preview(Element&, const ToolbarPlacement&, const ToolbarDrag&, float x, float y) const;
  // Resolve the visible drop index to a child index, including hidden siblings.
  int commit(Element&, ToolbarPlacement&, const ToolbarDropTarget&) const;
  void place(Element&, ToolbarPlacement&, int index = -1) const;
  void constrain(ToolbarPlacement&) const;
};
} // namespace gUIkits
