/*
 * gUIkits - DividerWidget Implementation
 */

#include <gUIkits/components/divider_widget.h>
#include "components/common/part_style.h"
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <graphics/svg_path_format.h>

namespace gUIkits {

DividerWidget::DividerWidget(Orientation orientation) : orientation_(orientation) {}

void DividerWidget::sync_host_semantics() {
  set_host_attribute("role", "separator");
  set_host_attribute("aria-orientation",
                     orientation_ == Orientation::Vertical ? "vertical"
                                                           : "horizontal");
}

void DividerWidget::build_semantic_tree() {
  detail::virtual_part(create_part("divider-part", "line"));
}

void DividerWidget::set_orientation(Orientation orientation) {
  orientation_ = orientation;
  sync_host_semantics();
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void DividerWidget::set_label(const std::string& label) {
  label_ = label;
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void DividerWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  const auto& style = elem.computed_style();
  const auto* line = part("line");
  const auto ink = detail::control_ink(style, {.78f, .78f, .78f, 1});
  const auto stroke = Paint::solid(detail::part_border(line, ink));
  const float thickness = detail::part_stroke(line, 1);
  const auto pattern = line ? line->computed_style().border_style[0] : BorderStyle::Solid;
  const bool vertical = orientation_ == Orientation::Vertical;
  const float mid = (vertical ? elem.width() : elem.height()) / 2;
  auto segment = [&](float start, float end) {
    if (end <= start || thickness <= 0 || pattern == BorderStyle::None) return;
    auto draw = [&](float a, float b) {
      const float x1 = vertical ? mid : a, x2 = vertical ? mid : b;
      const float y1 = vertical ? a : mid, y2 = vertical ? b : mid;
      if (commands.capabilities().path_drawing) {
        char path[128];
        graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g", x1, y1, x2, y2);
        commands.stroke_path(path, stroke, thickness);
      } else {
        commands.draw_line(x1, y1, x2, y2, stroke, thickness);
      }
    };
    const bool dotted = pattern == BorderStyle::Dotted;
    if (!dotted && pattern != BorderStyle::Dashed) return draw(start, end);
    const float unit = std::max(1.f, thickness);
    const float step = std::max(unit * (dotted ? 3 : 5), (end - start) / 4096);
    for (int i = 0; i < 4096; ++i) {
      const float a = start + i * step;
      if (a >= end) break;
      if (!dotted) draw(a, std::min(a + 3 * unit, end));
      else if (a + thickness <= end) {
        const float center = a + thickness / 2;
        commands.draw_circle(vertical ? mid : center, vertical ? center : mid,
                             thickness / 2, stroke, Paint::none(), 0);
      }
    }
  };
  if (vertical || label_.empty()) return segment(0, vertical ? elem.height() : elem.width());
  const float gap = 8, center = elem.width() / 2;
  const float width = std::min(approximate_segmented_text_width(&style, label_),
                               std::max(0.f, elem.width() - gap * 2 - 24));
  segment(0, center - width / 2 - gap);
  segment(center + width / 2 + gap, elem.width());
  emit_text_block(commands, layout_text_block(&style, label_, center - width / 2, 0, width,
                                               elem.height(), ink, TextVerticalAlign::Middle));
}

bool DividerWidget::handle_event(const Event&, Element&) { return false; }

} // namespace gUIkits
