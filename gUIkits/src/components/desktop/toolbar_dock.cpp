#include <gUIkits/components/toolbar_dock.h>
#include <gUIkits/core/box.h>
#include <gUIkits/render_command.h>
#include <cmath>
#include <gUIkits/core/element.h>
#include <gUIkits/detail/css_render_transform.h>
#include <algorithm>

namespace gUIkits {
namespace {
bool shown(const Element& el) {
  return el.is_visible() && !el.has_class("hidden");
}
}

void ToolbarGripWidget::unbind() {
  on_drag_start = {};
  on_drag_move = {};
  on_drag_end = {};
  on_double_click = {};
  on_key = {};
  pressed_ = false;
  dragging_ = false;
}

void ToolbarGripWidget::emit_render_commands(const Element& host, RenderCommandList& draw) {
  const auto color = host.computed_style().text_color;
  const bool horizontal_dots = host.width() > host.height();
  const int cols = horizontal_dots ? 3 : 2;
  const int rows = horizontal_dots ? 2 : 3;
  constexpr float dot = 2.0f;
  constexpr float gap = 2.5f;
  const float grid_w = cols * dot + (cols - 1) * gap;
  const float grid_h = rows * dot + (rows - 1) * gap;
  const float start_x = std::floor((host.width() - grid_w) * 0.5f);
  const float start_y = std::floor((host.height() - grid_h) * 0.5f);
  for (int r = 0; r < rows; ++r) {
    for (int c = 0; c < cols; ++c) {
      draw.draw_rect(start_x + c * (dot + gap), start_y + r * (dot + gap),
                     dot, dot, 1.f, Paint::solid(color), Paint::none(), 0);
    }
  }
}

bool ToolbarGripWidget::handle_event(const Event& event, Element& host) {
  using Clock = std::chrono::steady_clock;
  switch (event.type) {
  case EventType::MouseDown: {
    if (event.button != MouseButton::Left) return false;
    const auto now = Clock::now();
    const bool quick = has_last_click_ &&
        std::chrono::duration_cast<std::chrono::milliseconds>(now - last_click_).count() <= 360 &&
        std::hypot(event.x - last_click_x_, event.y - last_click_y_) <= 6.0f;
    double_click_armed_ = quick;
    last_click_ = now;
    last_click_x_ = event.x;
    last_click_y_ = event.y;
    has_last_click_ = true;
    origin_x_ = event.x;
    origin_y_ = event.y;
    pressed_ = true;
    dragging_ = false;
    return true;
  }
  case EventType::MouseMove:
    if (!pressed_) return false;
    if (!dragging_) {
      if (std::hypot(event.x - origin_x_, event.y - origin_y_) < 4.0f) return true;
      dragging_ = true;
      double_click_armed_ = false;
      host.add_class("dragging");
      if (on_drag_start) on_drag_start(origin_x_, origin_y_);
    }
    if (on_drag_move) on_drag_move(event.x, event.y);
    return true;
  case EventType::MouseUp: {
    if (!pressed_ || event.button != MouseButton::Left) return false;
    const bool was_dragging = dragging_;
    const bool double_clicked = !was_dragging && double_click_armed_;
    pressed_ = false;
    dragging_ = false;
    double_click_armed_ = false;
    host.remove_class("dragging");
    if (was_dragging) {
      if (on_drag_end) on_drag_end(event.x, event.y, false);
    } else if (double_clicked && on_double_click) {
      on_double_click();
    }
    return true;
  }
  case EventType::FocusOut:
    if (dragging_) {
      pressed_ = false;
      dragging_ = false;
      host.remove_class("dragging");
      if (on_drag_end) on_drag_end(origin_x_, origin_y_, true);
    } else {
      pressed_ = false;
    }
    return false;
  case EventType::KeyDown: {
    if (dragging_ && event.key == KeyCode::Escape) {
      pressed_ = false;
      dragging_ = false;
      host.remove_class("dragging");
      if (on_drag_end) on_drag_end(origin_x_, origin_y_, true);
      return true;
    }
    if (!dragging_ && on_key &&
        (event.key == KeyCode::Left || event.key == KeyCode::Right ||
         event.key == KeyCode::Up || event.key == KeyCode::Down ||
         event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter ||
         event.key == KeyCode::Space)) {
      const bool shift = (event.mods & static_cast<int>(KeyMod::Shift)) != 0;
      return on_key(event.key, shift);
    }
    return false;
  }
  default: return false;
  }
}

void ToolbarPlacement::dock_back() {
  dock = home || last_dock == ToolbarDock::Floating ? ToolbarDock::Top : last_dock;
  own_row = false;
  visible = true;
}

void ToolbarPlacement::detach() {
  if (dock != ToolbarDock::Floating) last_dock = dock;
  dock = ToolbarDock::Floating;
  own_row = false;
}

Element& ToolbarDockLayout::container(ToolbarDock dock) const {
  switch (dock) {
    case ToolbarDock::Top: return top;
    case ToolbarDock::Bottom: return bottom;
    case ToolbarDock::Left: return left;
    case ToolbarDock::Right: return right;
    case ToolbarDock::Floating: return floating;
  }
  return top;
}

void ToolbarDockLayout::constrain(ToolbarPlacement& bar) const {
  const float width = viewport.width(), height = viewport.height();
  if (width <= 0 || height <= 0) return;
  bar.float_x = std::clamp(bar.float_x, 8.f, std::max(8.f, width - bar.float_width - 8.f));
  bar.float_y = std::clamp(bar.float_y, top_inset + 4.f,
      std::max(top_inset + 4.f, height - bottom_inset - bar.float_height - 4.f));
}

void ToolbarDockLayout::place(Element& el, ToolbarPlacement& bar, int insert_index) const {
  const bool floating = bar.dock == ToolbarDock::Floating;
  if (!floating) bar.last_dock = bar.dock;
  auto& target_parent = bar.home && !floating ? *bar.home : container(bar.dock);
  if (bar.home && el.parent_elem() != &target_parent) {
    // Keep a hidden marker for the exact position while this group is detached.
    auto& home = *bar.home;
    if (!bar.slot) {
      bar.slot = el.owner_box_->create("div");
      bar.slot->add_class("hidden");
      bar.slot->set_attribute("hidden", "true");
    }
    std::size_t pos = 0;
    while (pos < home.child_count() && home.child_at(pos) != (floating ? &el : bar.slot)) ++pos;
    if (floating) {
      home.insert_child(bar.slot, pos);
    } else {
      home.remove_child(bar.slot);
      insert_index = static_cast<int>(pos);
    }
  }
  if (el.parent_elem() != &target_parent || insert_index >= 0) {
    if (auto* old_parent = el.parent_elem()) old_parent->remove_child(&el);
    if (insert_index >= 0) {
      const auto clamped = std::min<std::size_t>(static_cast<std::size_t>(insert_index), target_parent.child_count());
      target_parent.insert_child(&el, clamped);
    } else {
      target_parent.append(&el);
    }
  }
  const bool vertical = !bar.home && (bar.dock == ToolbarDock::Left || bar.dock == ToolbarDock::Right);
  el.set_attribute("aria-orientation", vertical ? "vertical" : "horizontal");
}

void ToolbarDrag::begin(const Element& wb, const Element& bar_el, const ToolbarPlacement& entry, float x, float y) {
  const auto local = detail::css_render_to_local(&wb, {x, y});
  const float rel_x = local.x - (bar_el.absolute_x() - wb.absolute_x());
  const float rel_y = local.y - (bar_el.absolute_y() - wb.absolute_y());
  saved_x = entry.float_x;
  saved_y = entry.float_y;
  if (entry.dock == ToolbarDock::Floating) {
    grab_x = std::clamp(rel_x, 0.0f, std::max(16.0f, bar_el.width()));
    grab_y = std::clamp(rel_y, 0.0f, std::max(16.0f, bar_el.height()));
  } else {
    grab_x = std::clamp(rel_x, 0.0f, std::max(24.0f, bar_el.width() * 0.5f));
    grab_y = std::clamp(rel_y, 0.0f, 20.0f);
  }
}

void ToolbarDrag::cancel(ToolbarPlacement& bar) const {
  bar.float_x = saved_x;
  bar.float_y = saved_y;
}

int ToolbarDockLayout::commit(Element& bar_el, ToolbarPlacement& entry, const ToolbarDropTarget& target) const {
  entry.dock = target.dock;
  entry.own_row = (target.dock == ToolbarDock::Top || target.dock == ToolbarDock::Bottom) && target.own_row;
  int insert_index = -1;
  if (!entry.home && target.index >= 0) {
    int visible_count = 0;
    insert_index = 0;
    auto& dock = container(target.dock);
    dock.for_each_child([&](gUIkits::Element* child) {
      if (child == &bar_el || visible_count >= target.index) return;
      if (shown(*child)) ++visible_count;
      ++insert_index;
    });
  }
  if (target.dock == ToolbarDock::Floating) {
    entry.float_x = target.float_x;
    entry.float_y = target.float_y;
  }
  return insert_index;
}

ToolbarDropTarget ToolbarDockLayout::preview(Element& bar_el, const ToolbarPlacement& bar,
                                             const ToolbarDrag& drag, float mx, float my) const {
  auto& wb = viewport;
  const auto local = gUIkits::detail::css_render_to_local(&wb, {mx, my});
  const float lx = local.x;
  const float ly = local.y;
  const float wb_w = std::max(1.0f, wb.width());
  const float wb_h = std::max(1.0f, wb.height());
  const float wb_ax = wb.absolute_x();
  const float wb_ay = wb.absolute_y();
  auto& top_dock = top;
  auto& bottom_dock = bottom;
  auto& left_dock = left;
  auto& right_dock = right;
  const float top_edge = top_inset;
  const float bottom_edge = wb_h - bottom_inset;
  const float top_dock_bottom = shown(top_dock) ? (top_dock.absolute_y() - wb_ay) + top_dock.height() : top_edge;
  const float bottom_dock_top = shown(bottom_dock) ? (bottom_dock.absolute_y() - wb_ay) : bottom_edge;
  const float left_dock_right = shown(left_dock) ? (left_dock.absolute_x() - wb_ax) + left_dock.width() : 0.0f;
  const float right_dock_left = shown(right_dock) ? (right_dock.absolute_x() - wb_ax) : wb_w;

  const bool attached = bar.home && bar.dock != ToolbarDock::Floating;
  const float est_w = std::min(std::max(1.f, wb_w - 24.f),
                               attached ? std::max(92.f, bar_el.width() + 34.f) : bar.float_width);
  const float est_h = attached ? std::max(32.f, bar_el.height() + 2.f) : bar.float_height;

  ToolbarDropTarget target;
  target.float_x = std::clamp(lx - drag.grab_x, 8.0f, std::max(8.0f, wb_w - est_w - 8.0f));
  target.float_y = std::clamp(ly - drag.grab_y, top_edge + 4.0f,
                              std::max(top_edge + 4.0f, bottom_edge - est_h - 4.0f));

  // Context controls belong to a specific view. Drag them back anywhere over their home
  // view/header or near the top dock to put them back.
  if (bar.home) {
    const auto& home = *bar.home;
    const float x = home.absolute_x() - wb_ax;
    const float y = home.absolute_y() - wb_ay;
    const float h = std::max(home.height(), 56.0f);
    const bool over_home = lx >= x - 16.0f && lx <= x + home.width() + 16.0f &&
                           ly >= y - 20.0f && ly <= y + h + 16.0f;
    if (bar.dock == ToolbarDock::Floating &&
        (ly <= std::max(top_edge + 44.0f, top_dock_bottom + 14.0f) || over_home)) {
      target.dock = ToolbarDock::Top;
      target.preview_x = x;
      target.preview_y = y;
      target.preview_w = std::max(40.0f, home.width());
      target.preview_h = std::min(30.0f, std::max(8.0f, home.height()));
    } else {
      target.dock = ToolbarDock::Floating;
      target.preview_x = target.float_x;
      target.preview_y = target.float_y;
      target.preview_w = est_w;
      target.preview_h = est_h;
    }
    return target;
  }

  auto classify_horizontal_dock = [&](ToolbarDock dock, gUIkits::Element& container,
                                      float default_y, bool break_below) {
    target.dock = dock;
    int idx = 0;
    int other_count = 0;
    float min_top = bottom_edge;
    float max_bottom = top_edge;
    float preview_x = 0.0f;
    float preview_y = default_y;
    float preview_w = wb_w;
    float preview_h = 34.0f;
    bool placed = false;

    container.for_each_child([&](gUIkits::Element* child) {
      if (child == &bar_el || !shown(*child)) return;
      ++other_count;
      const float cy = child->absolute_y() - wb_ay;
      min_top = std::min(min_top, cy);
      max_bottom = std::max(max_bottom, cy + child->height());
    });

    if (other_count == 0) {
      target.index = 0;
      target.own_row = false;
      target.preview_x = 0.0f;
      target.preview_y = std::clamp(default_y, top_edge, std::max(top_edge, bottom_edge - 34.0f));
      target.preview_w = wb_w;
      target.preview_h = 34.0f;
      return target;
    }

    const bool want_new_row = break_below
        ? (ly > max_bottom - 4.0f && ly >= top_edge + 28.0f)
        : (ly < min_top + 4.0f && ly <= bottom_edge - 28.0f);
    if (want_new_row) {
      target.index = break_below ? other_count : 0;
      target.own_row = true;
      target.preview_x = 0.0f;
      target.preview_y = std::clamp(break_below ? (max_bottom - 3.0f) : (min_top - 5.0f),
                                    top_edge, std::max(top_edge, bottom_edge - 8.0f));
      target.preview_w = wb_w;
      target.preview_h = 8.0f;
      return target;
    }

    target.own_row = false;
    container.for_each_child([&](gUIkits::Element* child) {
      if (child == &bar_el || !shown(*child)) return;
      const float cx = child->absolute_x() - wb_ax;
      const float cy = child->absolute_y() - wb_ay;
      const float cw = child->width();
      const float ch = child->height();
      if (ly > cy + ch) {
        ++idx;
        preview_x = cx + cw - 3.0f;
        preview_y = cy + 2.0f;
        preview_w = 6.0f;
        preview_h = std::max(24.0f, ch - 4.0f);
      } else if (ly >= cy - 8.0f && ly <= cy + ch + 8.0f) {
        if (lx > cx + cw * 0.5f) {
          ++idx;
          preview_x = cx + cw - 3.0f;
          preview_y = cy + 2.0f;
          preview_w = 6.0f;
          preview_h = std::max(24.0f, ch - 4.0f);
        } else if (!placed) {
          preview_x = cx;
          preview_y = cy + 2.0f;
          preview_w = 6.0f;
          preview_h = std::max(24.0f, ch - 4.0f);
          placed = true;
        }
      } else if (!placed) {
        preview_x = cx;
        preview_y = cy + 2.0f;
        preview_w = 6.0f;
        preview_h = std::max(24.0f, ch - 4.0f);
        placed = true;
      }
    });
    target.index = idx;
    target.preview_x = std::clamp(preview_x, 0.0f, std::max(0.0f, wb_w - 6.0f));
    target.preview_y = std::clamp(preview_y, top_edge, std::max(top_edge, bottom_edge - preview_h));
    target.preview_w = preview_w;
    target.preview_h = preview_h;
    return target;
  };

  if (ly <= std::max(top_edge + 46.0f, top_dock_bottom + 16.0f))
    return classify_horizontal_dock(ToolbarDock::Top, top_dock, top_edge, true);

  if (ly >= std::min(bottom_edge - 46.0f, bottom_dock_top - 16.0f))
    return classify_horizontal_dock(ToolbarDock::Bottom, bottom_dock, bottom_edge - 34.0f, false);

  auto classify_side = [&](Element& side, ToolbarDock dock, float initial_x) {
    target.dock = dock;
    int idx = 0;
    int other_count = 0;
    float preview_x = initial_x;
    bool placed = false;
    side.for_each_child([&](gUIkits::Element* child) {
      if (child == &bar_el || !shown(*child)) return;
      ++other_count;
      const float cx = child->absolute_x() - wb_ax;
      const float mid = cx + child->width() * 0.5f;
      if (lx > mid) {
        ++idx;
        preview_x = cx + child->width() - 4.0f;
      } else if (!placed) {
        preview_x = cx;
        placed = true;
      }
    });
    target.index = idx;
    target.preview_x = std::clamp(preview_x, 0.0f, std::max(0.0f, wb_w - 8.0f));
    target.preview_y = top_dock_bottom;
    target.preview_w = other_count > 0 ? 8.0f : 36.0f;
    target.preview_h = std::max(40.0f, bottom_dock_top - top_dock_bottom);
    return target;
  };
  if (lx <= std::max(52.f, left_dock_right + 14.f))
    return classify_side(left_dock, ToolbarDock::Left, 0.f);
  if (lx >= std::min(wb_w - 52.f, right_dock_left - 14.f))
    return classify_side(right_dock, ToolbarDock::Right, wb_w - 36.f);

  target.dock = ToolbarDock::Floating;
  target.index = -1;
  target.preview_x = target.float_x;
  target.preview_y = target.float_y;
  target.preview_w = est_w;
  target.preview_h = est_h;
  return target;
}

} // namespace gUIkits
