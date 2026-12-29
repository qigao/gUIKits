/*
 * gUIkits - BadgeWidget Implementation
 */
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_style.h"

namespace gUIkits {

BadgeWidget::BadgeWidget(const std::string& text) : text_(text) {}

void BadgeWidget::sync_host_semantics() {
  set_host_attribute("role", "status");
  set_host_boolean_attribute("aria-hidden", !visible_);
  set_host_data_state("visible", "hidden", visible_);
  set_host_boolean_attribute("data-dot", dot_);

  if (count_ > 0) {
    set_host_attribute("data-count", std::to_string(count_));
  } else {
    clear_host_attribute("data-count");
  }

  if (!text_.empty()) {
    set_host_attribute("data-value", text_);
    set_host_attribute("aria-label", text_);
  } else if (dot_) {
    clear_host_attribute("data-value");
    set_host_attribute("aria-label", "Badge");
  } else {
    clear_host_attribute("data-value");
    clear_host_attribute("aria-label");
  }
}

void BadgeWidget::set_count(int count) {
  count_ = count;
  if (count > 99) {
    text_ = "99+";
  } else if (count > 0) {
    text_ = std::to_string(count);
  } else {
    text_ = "";
  }
  changed();
}

void BadgeWidget::changed() {
  sync_host_semantics();
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void BadgeWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (!visible_ || elem.width() <= 0 || elem.height() <= 0) return;

  render_background(commands, elem);
  if (!dot_) {
    render_text(commands, elem);
  }
}

void BadgeWidget::render_background(RenderCommandList& commands, const Element& elem) {
  const auto fill = detail::part_fill(&elem, {.94f, .27f, .27f, 1});
  const float line = detail::part_stroke(&elem, 0);
  const float radius = detail::part_radius(&elem, std::min(elem.width(), elem.height()) / 2);
  commands.draw_rect(0, 0, elem.width(), elem.height(), radius, Paint::solid(fill),
                     line > 0 ? Paint::solid(elem.computed_style().border_color) : Paint::none(), line);
}

void BadgeWidget::render_text(RenderCommandList& commands, const Element& elem) {
  if (text_.empty()) return;
  const auto* style = &elem.computed_style();
  const auto text_color = detail::control_ink(*style, Color::White);
  ComputedStyle text_style = *style;
  if (!style->has_text_align && style->text_align == TextAlign::Left) {
    text_style.text_align = TextAlign::Center;
  }
  const float pad_top = style->padding[0];
  const float pad_right = style->padding[1];
  const float pad_bottom = style->padding[2];
  const float pad_left = style->padding[3];
  const bool use_pad_x = (pad_left + pad_right) < elem.width();
  const bool use_pad_y = (pad_top + pad_bottom) < elem.height();
  const float content_x = use_pad_x ? pad_left : 0.0f;
  const float content_y = use_pad_y ? pad_top : 0.0f;
  const float content_w = use_pad_x ? (elem.width() - pad_left - pad_right) : elem.width();
  const float content_h = use_pad_y ? (elem.height() - pad_top - pad_bottom) : elem.height();
  const auto text_block = layout_text_block(
      &text_style, text_, content_x, content_y, content_w, content_h, text_color,
      TextVerticalAlign::Middle);
  emit_text_block(commands, text_block);
}

bool BadgeWidget::handle_event(const Event&, Element&) {
  return false;
}

} // namespace gUIkits
