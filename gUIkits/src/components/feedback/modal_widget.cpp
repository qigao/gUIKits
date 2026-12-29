/*
 * gUIkits - ModalWidget Implementation
 */

#include "components/common/part_transition.h"
#include <gUIkits/components/modal_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

ModalWidget::ModalWidget(const std::string& title) : title_(title) {}

const char* ModalWidget::side_name(Side side) {
  switch (side) {
    case Side::Left:
      return "left";
    case Side::Right:
      return "right";
    case Side::Top:
      return "top";
    case Side::Bottom:
      return "bottom";
    default:
      return "center";
  }
}

void ModalWidget::build_semantic_tree() {
  detail::virtual_part(create_part("modal-panel", "panel"));
  for (auto name : {"backdrop", "close", "divider"})
    detail::virtual_part(create_part("modal-part", name));
}

void ModalWidget::sync_host_semantics() {
  set_host_attribute("role", "dialog");
  set_host_attribute("data-state", open_ ? "open" : "closed");
  set_host_boolean_attribute("aria-modal", open_);
  set_host_boolean_attribute("aria-hidden", !open_);
  if (side_ != Side::Center) {
    set_host_attribute("data-side", side_name(side_));
  } else {
    clear_host_attribute("data-side");
  }
  if (title_.empty()) {
    clear_host_attribute("aria-label");
  } else {
    set_host_attribute("aria-label", title_);
  }
}

void ModalWidget::set_open(bool open) {
  if (open_ == open) return;
  open_ = open;
  from_ = opacity_;
  timing_ = detail::part_transition(part("panel"));
  sync_host_semantics();
  auto* host = host_element();
  if (!host || detail::part_progress(*host, timing_) == 1)
    opacity_ = open ? 1.f : 0.f;
  dirty_ = true;
  if (host) {
    host->mark_paint_dirty();
    if (auto* box = host->owner_box_) {
      if (needs_frame_update(*host)) box->request_animation_frame();
      if (!open) {
        auto inside = [host](Element* e) {
          for (; e; e = e->parent_elem()) if (e == host) return true;
          return false;
        };
        if (auto* captured = box->capturing_element(); inside(captured))
          box->release_mouse_capture(captured);
        if (inside(box->focused_element())) box->set_focus(nullptr);
      }
    }
  }
  if (!open && on_close_) on_close_();
}

void ModalWidget::open() { set_open(true); }
void ModalWidget::close() { set_open(false); }

void ModalWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (opacity_ <= 0) return;
  emit_overlay_background(commands, elem);
  render_dialog(commands, elem);
}

void ModalWidget::emit_overlay_background(RenderCommandList& commands, const Element& elem) {
  auto backdrop = detail::part_fill(part("backdrop"), {0, 0, 0, .5f});
  backdrop.a *= opacity_;

  commands.draw_rect(0, 0, elem.width(), elem.height(), 0,
                     Paint::solid(backdrop),
                     Paint::none(), 0);
}

ModalWidget::DialogBounds ModalWidget::current_dialog_bounds(
    const Element& elem) const {
  const auto* panel = part("panel");
  const bool vertical = side_ == Side::Top || side_ == Side::Bottom;
  const bool horizontal = side_ == Side::Left || side_ == Side::Right;
  const float width = elem.width(), height = elem.height();
  const float w = detail::part_width(panel, vertical ? width : std::min(500.f, width - 40));
  const float h = detail::part_height(panel, horizontal ? height : std::min(400.f, height - 40));
  const float scale = side_ == Side::Center ? .9f + .1f * opacity_ : 1.f;
  DialogBounds bounds{0, 0, std::clamp(w, 0.f, width) * scale,
                            std::clamp(h, 0.f, height) * scale};
  const float slide = (1.f - opacity_) * 24.f;
  switch (side_) {
    case Side::Left: bounds.x = -slide; break;
    case Side::Right: bounds.x = width - bounds.w + slide; break;
    case Side::Top: bounds.y = -slide; break;
    case Side::Bottom: bounds.y = height - bounds.h + slide; break;
    case Side::Center:
      bounds.x = (width - bounds.w) / 2;
      bounds.y = (height - bounds.h) / 2;
      break;
  }
  return bounds;
}

void ModalWidget::render_dialog(RenderCommandList& commands, const Element& elem) {
  const auto* style = &elem.computed_style();
  const auto* panel = part("panel");
  const auto [render_x, render_y, render_w, render_h] = current_dialog_bounds(elem);
  if (render_w <= 0 || render_h <= 0) return;
  const float radius = detail::part_radius(panel, 12);
  auto bg_with_alpha = detail::part_fill(panel, Color::White);
  bg_with_alpha.a *= opacity_;

  commands.draw_rect(render_x + 4, render_y + 4, render_w, render_h, radius,
                     Paint::solid(Color{0.0f, 0.0f, 0.0f, 0.16f * opacity_}),
                     Paint::none(), 0);
  commands.draw_rect(render_x, render_y, render_w, render_h, radius,
                     Paint::solid(bg_with_alpha), Paint::none(), 0);

  if (opacity_ > 0.5f) {
    render_header(commands, elem, render_x, render_y, render_w);
    if (!elem.text().empty()) {
      Color text = detail::part_ink(panel, detail::control_ink(*style, Color::Black));
      text.a *= opacity_;
      const auto body = layout_text_block(style, elem.text(), render_x + 20.0f,
          render_y + 70.0f, std::max(0.0f, render_w - 40.0f),
          std::max(0.0f, render_h - 82.0f), text, TextVerticalAlign::Top);
      emit_text_block(commands, body);
    }
  }
}

void ModalWidget::render_header(RenderCommandList& commands, const Element& elem,
                                float dialog_x, float dialog_y, float dialog_w) {
  const auto* style = &elem.computed_style();

  const auto text_color = detail::part_ink(part("panel"), detail::control_ink(*style, Color::Black));
  constexpr float header_height = 56;
  if (!title_.empty()) {
    Color title_color = text_color;
    title_color.a *= opacity_;
    const auto text_block = layout_text_block(
        style, title_, dialog_x + 20.0f, dialog_y,
        std::max(0.0f, dialog_w - 64.0f), header_height, title_color,
        TextVerticalAlign::Middle);
    emit_text_block(commands, text_block);
  }

  if (show_close_) {
    float x = dialog_x + dialog_w - 36;
    float y = dialog_y + header_height / 2;
    auto close_color = detail::part_ink(part("close"), {.39f, .39f, .39f, 1});
    close_color.a *= opacity_;
    const float stroke = detail::part_stroke(part("close"), 2);
    char close_path[128];
    gUIkits::graphics::format_svg_path(close_path, sizeof(close_path), "M %.4g %.4g L %.4g %.4g M %.4g %.4g L %.4g %.4g",
             x - 6, y - 6, x + 6, y + 6,
             x + 6, y - 6, x - 6, y + 6);
    if (commands.capabilities().path_drawing) {
      commands.stroke_path(close_path, Paint::solid(close_color), stroke);
    } else {
      commands.draw_line(x - 6, y - 6, x + 6, y + 6, Paint::solid(close_color), stroke);
      commands.draw_line(x + 6, y - 6, x - 6, y + 6, Paint::solid(close_color), stroke);
    }
  }

  auto color = detail::part_ink(part("divider"), {.90f, .91f, .92f, 1});
  color.a *= opacity_;
  const float width = detail::part_stroke(part("divider"), 1);
  if (width <= 0) return;
  const float y = dialog_y + header_height;
  if (commands.capabilities().path_drawing) {
    char path[128];
    graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g",
                              dialog_x, y, dialog_x + dialog_w, y);
    commands.stroke_path(path, Paint::solid(color), width);
  } else {
    commands.draw_line(dialog_x, y, dialog_x + dialog_w, y, Paint::solid(color), width);
  }
}

bool ModalWidget::handle_event(const Event& event, Element& elem) {
  if (!open_) return false;

  if (event.type == EventType::KeyDown && event.key == KeyCode::Escape) {
    close();
    elem.mark_paint_dirty();
    return true;
  }

  if (event.type == EventType::MouseDown) {
    const auto bounds = current_dialog_bounds(elem);
    float dialog_w = bounds.w;
    float dialog_h = bounds.h;
    float dialog_x = bounds.x;
    float dialog_y = bounds.y;

    const gUIkits::graphics::Vec2 local_pos =
        detail::css_render_to_local(&elem, gUIkits::graphics::Vec2(event.x, event.y));
    float local_x = local_pos.x;
    float local_y = local_pos.y;

    if (local_x < dialog_x || local_x > dialog_x + dialog_w ||
        local_y < dialog_y || local_y > dialog_y + dialog_h) {
      if (close_on_overlay_) {
        close();
        elem.mark_paint_dirty();
      }
      return true;
    }

    if (show_close_) {
      float close_x = dialog_x + dialog_w - 36;
      float close_y = dialog_y + 28;
      if (std::abs(local_x - close_x) < 12 && std::abs(local_y - close_y) < 12) {
        close();
        elem.mark_paint_dirty();
        return true;
      }
    }

    return true;
  }

  return open_;
}

void ModalWidget::update(float, Element& elem) {
  const float t = detail::part_progress(elem, timing_);
  const float target = open_ ? 1.f : 0.f;
  opacity_ = t >= 1 ? target : from_ + (target - from_) * t;
  elem.mark_paint_dirty();
  if (elem.owner_box_ && needs_frame_update(elem))
    elem.owner_box_->request_animation_frame();
}

} // namespace gUIkits
