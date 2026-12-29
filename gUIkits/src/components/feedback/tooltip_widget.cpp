/*
 * gUIkits - TooltipWidget Implementation
 */

#include <gUIkits/components/tooltip_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include "components/common/overlay_style.h"
#include <stdexcept>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <graphics/svg_path_format.h>

namespace gUIkits {

TooltipWidget::TooltipWidget(const std::string& text) : text_(text) {}

void TooltipWidget::build_semantic_tree() {
  detail::virtual_part(create_part("tooltip-part", "arrow"));
}

void TooltipWidget::set_delay(float ms) {
  if (!std::isfinite(ms) || ms < 0) throw std::invalid_argument("tooltip: invalid delay");
  delay_ = ms;
}

void TooltipWidget::show() {
  target_visible_ = true;
  if (auto* host = host_element(); host && host->owner_box_) host->owner_box_->request_animation_frame();
}

void TooltipWidget::hide() {
  target_visible_ = false;
  if (auto* host = host_element(); host && host->owner_box_) host->owner_box_->request_animation_frame();
}

bool TooltipWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                           float available_height, float& out_width,
                                           float& out_height) const {
  (void)available_width;
  (void)available_height;
  const auto& measure_style = elem.computed_style();
  const float text_width =
      text_.empty() ? 48.0f : approximate_segmented_text_width(&measure_style, text_);
  out_width = std::max(80.0f, text_width + 24.0f);
  out_height = std::max(32.f, measure_style.font_size + 12);
  return true;
}

void TooltipWidget::sync_host_semantics() {
  const char* side = "top";
  switch (resolved_side()) {
    case Position::Top:
      side = "top";
      break;
    case Position::Bottom:
      side = "bottom";
      break;
    case Position::Left:
      side = "left";
      break;
    case Position::Right:
      side = "right";
      break;
  }
  set_host_attribute("role", "tooltip");
  if (visible_) {
    set_host_attribute("data-state", "open");
  } else if (pending_) {
    set_host_attribute("data-state", "delayed-open");
  } else {
    set_host_attribute("data-state", "closed");
  }
  set_host_attribute("data-side", side);
  set_host_boolean_attribute("aria-hidden", !visible_);
  if (text_.empty()) {
    clear_host_attribute("aria-label");
  } else {
    set_host_attribute("aria-label", text_);
  }
}

// The tooltip is a passive overlay. Compute the anchor and clipping boundary
// in its local coordinate space so scrolling and translated parents are included.
bool TooltipWidget::place(const Element& elem) {
  if (anchor_.empty()) return true;
  if (!elem.owner_box_ || !elem.parent_elem()) return false;
  auto* target = elem.owner_box_->get_by_id(anchor_);
  if (!target || target == &elem || !target->is_effectively_visible()) return false;
  const auto anchor = detail::css_render_world_bounds(target);
  const auto bounds = detail::css_render_world_bounds(elem.parent_elem());
  auto local = [&](float x, float y) {
    return detail::css_render_to_local(&elem, graphics::Vec2(x, y));
  };
  const auto a = local(anchor.x, anchor.y);
  const auto b = local(anchor.x + anchor.width, anchor.y + anchor.height);
  const auto start = local(std::max(0.f, bounds.x), std::max(0.f, bounds.y));
  const auto end = local(std::min(elem.owner_box_->viewport_width(), bounds.x + bounds.width),
                         std::min(elem.owner_box_->viewport_height(), bounds.y + bounds.height));
  if (a.x >= end.x || a.y >= end.y || b.x <= start.x || b.y <= start.y) return false;
  const float w = elem.width(), h = elem.height();
  const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2;
  const float gap = std::max(0.f, elem.computed_style().gap);
  const float left = a.x - start.x, right = end.x - b.x;
  const float above = a.y - start.y, below = end.y - b.y;
  side_ = position_;
  if (side_ == Position::Top && above < h + gap && below > above) side_ = Position::Bottom;
  else if (side_ == Position::Bottom && below < h + gap && above > below) side_ = Position::Top;
  else if (side_ == Position::Left && left < w + gap && right > left) side_ = Position::Right;
  else if (side_ == Position::Right && right < w + gap && left > right) side_ = Position::Left;
  float x = cx - w / 2, y = cy - h / 2;
  switch (side_) {
    case Position::Top: y = a.y - gap - h; break;
    case Position::Bottom: y = b.y + gap; break;
    case Position::Left: x = a.x - gap - w; break;
    case Position::Right: x = b.x + gap; break;
  }
  const float inset = std::min(8.f, std::max(0.f, (end.x - start.x - w) / 2));
  offset_x_ = std::clamp(x, start.x + inset, std::max(start.x + inset, end.x - w - inset));
  offset_y_ = std::clamp(y, start.y, std::max(start.y, end.y - h));
  const float dx = std::min(18.f, w / 2), dy = std::min(18.f, h / 2);
  arrow_x_ = std::clamp(cx - offset_x_, dx, w - dx);
  arrow_y_ = std::clamp(cy - offset_y_, dy, h - dy);
  return true;
}

void TooltipWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (!detail::overlay_is_painting(elem, visible_) || !place(elem)) return;
  commands.save();
  if (!anchor_.empty()) commands.translate(offset_x_, offset_y_);
  render_background(commands, elem);
  render_text(commands, elem);
  commands.restore();
}

void TooltipWidget::render_background(RenderCommandList& commands, const Element& elem) {
  const auto fill = detail::part_fill(&elem, {.12f, .12f, .12f, .9f});
  const float line = detail::part_stroke(&elem, 0);
  commands.draw_rect(0, 0, elem.width(), elem.height(), detail::part_radius(&elem, 4),
                     Paint::solid(fill), line > 0 ? Paint::solid(elem.computed_style().border_color)
                                                 : Paint::none(), line);
  if (commands.capabilities().path_drawing) render_arrow(commands, elem, fill);
}

void TooltipWidget::render_arrow(RenderCommandList& commands, const Element& elem, Color fill) {
  const auto* arrow = part("arrow");
  const bool vertical = resolved_side() == Position::Top || resolved_side() == Position::Bottom;
  const float base = std::min(detail::part_width(arrow, 12), vertical ? elem.width() : elem.height()) / 2;
  const float depth = detail::part_height(arrow, 6);
  const auto color = detail::part_fill(arrow, fill);
  if (base <= 0 || depth <= 0 || color.a <= 0) return;
  const float cx = !vertical || anchor_.empty() ? elem.width() / 2 :
                   std::clamp(arrow_x_, base, elem.width() - base);
  const float cy = vertical || anchor_.empty() ? elem.height() / 2 :
                   std::clamp(arrow_y_, base, elem.height() - base);
  char path[256];
  const char* format = "M %.4g %.4g L %.4g %.4g L %.4g %.4g Z";
  if (vertical) {
    const bool top = resolved_side() == Position::Top;
    const float y = top ? elem.height() : 0;
    graphics::format_svg_path(path, sizeof(path), format,
                              cx - base, y, cx, top ? y + depth : -depth, cx + base, y);
  } else {
    const bool left = resolved_side() == Position::Left;
    const float x = left ? elem.width() : 0;
    graphics::format_svg_path(path, sizeof(path), format,
                              x, cy - base, left ? x + depth : -depth, cy, x, cy + base);
  }
  commands.fill_path(path, Paint::solid(color));
}

void TooltipWidget::render_text(RenderCommandList& commands, const Element& elem) {
  if (text_.empty()) return;
  const auto& style = elem.computed_style();
  const auto text_block = layout_text_block(
      &style, text_, 8, 0, std::max(0.f, elem.width() - 16), elem.height(),
      detail::control_ink(style, Color::White), TextVerticalAlign::Middle);
  emit_text_block(commands, text_block);
}

bool TooltipWidget::handle_event(const Event&, Element&) {
  // The parent or anchor owns interaction.
  return false;
}

void TooltipWidget::update(float delta_ms, Element& elem) {
  bool want = target_visible_;
  bool immediate = false;
  if (anchor_.empty()) {
    want |= elem.parent_elem() && elem.parent_elem()->has_state("hover");
  } else {
    host_text_ |= !elem.text().empty();
    if (host_text_ && text_ != elem.text()) {
      text_ = elem.text();
      elem.mark_paint_dirty();
    }
    auto* target = elem.owner_box_ ? elem.owner_box_->get_by_id(anchor_) : nullptr;
    if (const auto* open = elem.attribute("data-open")) {
      want = immediate = *open == "true";
    } else if (target) {
      immediate = target->has_state("focus");
      want |= immediate || (target->has_state("hover") && elem.owner_box_->media_environment().hover_available);
    }
    if (!target || !target->is_effectively_visible() || text_.empty()) want = false;
  }
  const bool was_visible = visible_;
  delay_timer_ = want ? delay_timer_ + std::max(0.f, delta_ms) : 0;
  visible_ = want && (was_visible || immediate || delay_timer_ >= delay_);
  pending_ = want && !visible_;
  if (visible_ && !anchor_.empty()) {
    const float x = offset_x_, y = offset_y_, ax = arrow_x_, ay = arrow_y_;
    const auto previous = side_;
    if (!place(elem)) {
      visible_ = false;
      delay_timer_ = 0;
    }
    if (x != offset_x_ || y != offset_y_ || ax != arrow_x_ || ay != arrow_y_ || previous != side_)
      elem.mark_paint_dirty();
  }
  if (was_visible != visible_) elem.mark_paint_dirty();
  if (pending_ && elem.owner_box_) elem.owner_box_->request_animation_frame();
  sync_host_semantics();
}

} // namespace gUIkits
