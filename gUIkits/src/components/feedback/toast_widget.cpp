/*
 * gUIkits - ToastWidget Implementation
 */

#include <gUIkits/components/toast_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include "components/common/overlay_style.h"
#include <stdexcept>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

ToastWidget::ToastWidget(const std::string& message, Type type)
    : message_(message), type_(type) {}

void ToastWidget::build_semantic_tree() {
  for (const char* name : {"icon", "action", "close"})
    detail::virtual_part(create_part("toast-part", name));
}

void ToastWidget::set_duration(float ms) {
  if (!std::isfinite(ms) || ms < 0) throw std::invalid_argument("toast: invalid duration");
  duration_ = ms;
  if (auto* host = host_element(); visible_ && host && host->owner_box_)
    host->owner_box_->request_animation_frame();
}

float ToastWidget::close_width() const {
  return detail::part_width(part("close"), 44);
}

bool ToastWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                         float available_height, float& out_width,
                                         float& out_height) const {
  (void)available_width;
  (void)available_height;
  const auto& measure_style = elem.computed_style();
  const float text_width =
      message_.empty() ? 120.0f : approximate_segmented_text_width(&measure_style, message_);
  out_width = std::max(240.0f, text_width + 44.f + close_width() + action_width(elem));
  out_height = 48.0f;
  return true;
}

void ToastWidget::sync_host_semantics() {
  const bool urgent = type_ == Type::Error || type_ == Type::Warning;
  set_host_attribute("role", urgent ? "alert" : "status");
  set_host_data_state("open", "closed", visible_);
  set_host_boolean_attribute("aria-hidden", !visible_);
  set_host_attribute("aria-live", urgent ? "assertive" : "polite");
  set_host_attribute("aria-atomic", "true");
  const char* type = "default";
  switch (type_) {
    case Type::Success: type = "success"; break;
    case Type::Error: type = "error"; break;
    case Type::Warning: type = "warning"; break;
    case Type::Info: type = "info"; break;
    default: break;
  }
  set_host_attribute("data-type", type);
  if (visible_)
    set_host_attribute("aria-label", action_.empty() ? message_ : message_ + " · " + action_);
  else
    clear_host_attribute("aria-label");
}

void ToastWidget::set_text_value(const std::string& value) {
  if (value_ == value) return;
  if (value.empty()) {
    close(false);
    return;
  }
  message_ = value;
  show();
}

void ToastWidget::show() {
  visible_ = true;
  value_ = message_;
  pressed_ = false;
  timer_ = drag_x_ = 0;
  sync_host_semantics();
  dirty_ = true;
  if (auto* el = host_element()) {
    const auto* key = el->attribute("data-key");
    key_ = key ? *key : "";
    el->mark_paint_dirty();
    if (el->owner_box_) el->owner_box_->request_animation_frame();
  }
}

void ToastWidget::close(bool notify) {
  if (!visible_) return;
  visible_ = pressed_ = false;
  value_.clear();
  drag_x_ = 0;
  sync_host_semantics();
  dirty_ = true;
  if (auto* el = host_element()) {
    el->mark_paint_dirty();
    if (el->owner_box_ && el->owner_box_->focused_element() == el)
      el->owner_box_->set_focus(nullptr);
  }
  if (notify) {
    emit_host_change("");
    if (on_dismiss_) on_dismiss_();
  }
}

void ToastWidget::hide() { close(true); }

void ToastWidget::activate() {
  const std::string message = message_;
  hide();
  emit_host_submit(message);
}

float ToastWidget::action_width(const Element& elem) const {
  if (action_.empty()) return 0;
  const float width = approximate_segmented_text_width(&elem.computed_style(), action_);
  const float intrinsic = std::clamp(width + 24.f, 52.f, std::max(52.f, elem.width() * .4f));
  return detail::part_width(part("action"), intrinsic);
}

Color ToastWidget::get_type_color() const {
  switch (type_) {
    case Type::Success: return {0.13f, 0.77f, 0.37f, 1.0f};    // Green
    case Type::Error:   return {0.94f, 0.27f, 0.27f, 1.0f};    // Red
    case Type::Warning: return {0.92f, 0.70f, 0.03f, 1.0f};    // Yellow
    case Type::Info:    return {0.23f, 0.51f, 0.96f, 1.0f};    // Blue
    default:            return {0.20f, 0.20f, 0.20f, 0.94f};   // Dark gray
  }
}

void ToastWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (!detail::overlay_is_painting(elem, visible_)) return;
  commands.save();
  commands.translate(drag_x_, 0);
  render_background(commands, elem);
  render_icon(commands, elem);
  render_text(commands, elem);
  render_close_button(commands, elem);
  commands.restore();
}

void ToastWidget::render_background(RenderCommandList& commands, const Element& elem) {
  const auto fill = detail::part_fill(&elem, get_type_color());
  const float radius = detail::part_radius(&elem, 8), line = detail::part_stroke(&elem, 0);
  if (fill.a > 0)
    commands.draw_rect(2, 2, elem.width(), elem.height(), radius,
                       Paint::solid(Color{0, 0, 0, .12f * fill.a}), Paint::none(), 0);
  commands.draw_rect(0, 0, elem.width(), elem.height(), radius, Paint::solid(fill),
                     line > 0 ? Paint::solid(elem.computed_style().border_color) : Paint::none(), line);
}

void ToastWidget::render_icon(RenderCommandList& commands, const Element& elem) {
  float icon_size = 20.0f;
  float padding = 12.0f;
  float cx = padding + icon_size / 2;
  float cy = elem.height() / 2;

  const auto icon_color = detail::part_ink(part("icon"), detail::control_ink(elem.computed_style(), Color::White));
  char path[256];

  switch (type_) {
    case Type::Success:
      // Checkmark
      gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
               cx - 6, cy, cx - 2, cy + 4, cx + 6, cy - 4);
      if (commands.capabilities().path_drawing) {
        commands.stroke_path(path, Paint::solid(icon_color), 2);
      }
      break;

    case Type::Error:
      // X mark
      gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g M %.4g %.4g L %.4g %.4g",
               cx - 5, cy - 5, cx + 5, cy + 5,
               cx + 5, cy - 5, cx - 5, cy + 5);
      if (commands.capabilities().path_drawing) {
        commands.stroke_path(path, Paint::solid(icon_color), 2);
      }
      break;

    case Type::Warning:
      // Triangle
      gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g Z",
               cx, cy - 7, cx + 8, cy + 6, cx - 8, cy + 6);
      if (commands.capabilities().path_drawing) {
        commands.stroke_path(path, Paint::solid(icon_color), 1.5f);
      }
      break;

    case Type::Info:
      // Circle
      commands.draw_circle(cx, cy, 8, Paint::none(), Paint::solid(icon_color), 1.5f);
      break;

    default:
      break;
  }
}

void ToastWidget::render_text(RenderCommandList& commands, const Element& elem) {
  const auto& style = elem.computed_style();
  const auto color = detail::control_ink(style, Color::White);
  const float end = elem.width() - close_width();
  const float action = std::min(action_width(elem), std::max(0.f, end));
  const float x = end - action;
  if (!message_.empty() && x > 44) {
    const auto text_block = layout_text_block(&style, message_, 44, 0, x - 44, elem.height(),
                                              color, TextVerticalAlign::Middle);
    emit_text_block(commands, text_block);
  }
  if (action > 0) {
    const auto ink = detail::part_ink(part("action"), color);
    const float width = approximate_segmented_text_width(&style, action_);
    commands.save();
    commands.clip_rect(x, 0, action, elem.height());
    commands.draw_text(action_, x + std::max(0.f, (action - width) / 2),
                       (elem.height() - style.font_size) / 2, style.font_family, style.font_size, true, ink);
    commands.restore();
  }
}

void ToastWidget::render_close_button(RenderCommandList& commands, const Element& elem) {
  const float width = std::min(elem.width(), close_width());
  if (width <= 0) return;
  const float cx = elem.width() - width / 2;
  const float cy = elem.height() / 2;
  const float arm = std::min(4.f, width / 3);
  auto ink = detail::control_ink(elem.computed_style(), Color::White);
  ink.a *= .78f;
  const auto close_color = detail::part_ink(part("close"), ink);

  char path[128];
  gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g M %.4g %.4g L %.4g %.4g",
           cx - arm, cy - arm, cx + arm, cy + arm,
           cx + arm, cy - arm, cx - arm, cy + arm);
  if (commands.capabilities().path_drawing) {
    commands.stroke_path(path, Paint::solid(close_color), 1.5f);
  }
}

bool ToastWidget::handle_event(const Event& event, Element& elem) {
  if (!visible_) return false;
  if (event.type == EventType::KeyDown) {
    if (event.key == KeyCode::Escape) {
      hide();
      return true;
    }
    if (action_width(elem) > 0 && elem.width() > close_width() &&
        (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter || event.key == KeyCode::Space)) {
      if (!event.repeat) activate();
      return true;
    }
  }
  if (event.type == EventType::FocusOut) {
    pressed_ = false;
    drag_x_ = 0;
    elem.mark_paint_dirty();
    return false;
  }
  if (event.type != EventType::MouseDown && !pressed_) return false;
  const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
  if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
    if (p.x < 0 || p.y < 0 || p.x >= elem.width() || p.y >= elem.height()) return false;
    if (p.x >= elem.width() - close_width()) {
      hide();
      return true;
    }
    start_x_ = p.x;
    start_y_ = p.y;
    pressed_ = true;
    return true;
  }
  if (event.type == EventType::MouseMove && pressed_) {
    drag_x_ = p.x - start_x_;
    elem.mark_paint_dirty();
    return true;
  }
  if (event.type == EventType::MouseUp && event.button == MouseButton::Left && pressed_) {
    pressed_ = false;
    drag_x_ = 0;
    elem.mark_paint_dirty();
    const float dx = std::abs(p.x - start_x_), dy = std::abs(p.y - start_y_);
    if (dx > elem.width() * .25f && dx > dy) {
      hide();
    } else if (dx <= 8 && dy <= 8 && p.x >= 0 && p.x < elem.width() &&
               p.y >= 0 && p.y < elem.height()) {
      const float close_x = elem.width() - close_width();
      const float action_x = close_x - action_width(elem);
      if (!action_.empty() && p.x >= action_x && start_x_ >= action_x && p.x < close_x)
        activate();
    }
    return true;
  }
  return false;
}

void ToastWidget::update(float delta_ms, Element& elem) {
  if (!visible_) return;
  // Repeated actions can have the same label but a new dismissal deadline.
  if (const auto* key = elem.attribute("data-key"); key && *key != key_) {
    key_ = *key;
    timer_ = 0;
  }
  const bool paused = pressed_ || elem.has_state("focus-visible") ||
                      (elem.has_state("hover") && elem.owner_box_ &&
                       elem.owner_box_->media_environment().hover_available);
  if (paused || duration_ == 0) return;
  timer_ += std::max(0.f, delta_ms);
  if (timer_ >= duration_) hide();
  else if (elem.owner_box_) elem.owner_box_->request_animation_frame();
}

} // namespace gUIkits
