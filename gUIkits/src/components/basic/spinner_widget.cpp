/*
 * gUIkits - SpinnerWidget Implementation
 */

#include "components/common/part_style.h"
#include <gUIkits/core/presentation.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <graphics/svg_path_format.h>
#include <cmath>
#include <string>
#include <utility>

namespace gUIkits {

constexpr float PI = 3.14159265358979f;

SpinnerWidget::SpinnerWidget(Variant variant) : variant_(variant) {}

void SpinnerWidget::build_semantic_tree() {
  detail::virtual_part(create_part("spinner-track", "track"));
}

void SpinnerWidget::sync_host_semantics() {
  set_host_attribute("role", "status");
  set_host_boolean_attribute("aria-busy", spinning_);
  set_host_attribute("data-state", spinning_ ? "spinning" : "stopped");
  switch (variant_) {
    case Variant::Dots:
      set_host_attribute("data-variant", "dots");
      break;
    case Variant::Bars:
      set_host_attribute("data-variant", "bars");
      break;
    case Variant::Ring:
    default:
      set_host_attribute("data-variant", "ring");
      break;
  }
}

void SpinnerWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (!spinning_) return;

  switch (variant_) {
    case Variant::Ring: render_ring(commands, elem); break;
    case Variant::Dots: render_dots(commands, elem); break;
    case Variant::Bars: render_bars(commands, elem); break;
  }
}

void SpinnerWidget::render_ring(RenderCommandList& commands, const Element& elem) {
  const auto color = detail::control_ink(elem.computed_style(), {.23f, .51f, .96f, 1});
  const auto track = detail::part_ink(part("track"), {.90f, .91f, .92f, 1});
  const float stroke_width = detail::part_stroke(part("track"), 3);

  float cx = elem.width() / 2;
  float cy = elem.height() / 2;
  float radius = std::min(cx, cy) - stroke_width;

  if (radius <= 0 || stroke_width <= 0) return;

  // Draw arc (270 degrees) as path
  float start_angle = motion::progress(elem) * 2 * PI;
  float arc_length = 270.0f * PI / 180.0f;

  // Build arc path as series of small line segments
  commands.draw_circle(cx, cy, radius, Paint::none(), Paint::solid(track), stroke_width);
  const bool use_path = commands.capabilities().path_drawing;
  float previous_x = 0, previous_y = 0;
  std::string path;
  if (use_path) path.reserve(1024);
  const int segments = 32;
  float step = arc_length / segments;

  for (int i = 0; i <= segments; i++) {
    float a = start_angle + i * step;
    float x = cx + radius * std::cos(a);
    float y = cy + radius * std::sin(a);

    if (!use_path) {
      if (i) commands.draw_line(previous_x, previous_y, x, y, Paint::solid(color), stroke_width);
      previous_x = x;
      previous_y = y;
      continue;
    }
    char segment[64];
    gUIkits::graphics::format_svg_path(segment, sizeof(segment),
                                    i == 0 ? "M %.4g %.4g" : " L %.4g %.4g", x, y);
    path += segment;
  }

  if (use_path) {
    commands.stroke_path(std::move(path), Paint::solid(color), stroke_width);
  }
}

void SpinnerWidget::render_dots(RenderCommandList& commands, const Element& elem) {
  const auto color = detail::control_ink(elem.computed_style(), {.23f, .51f, .96f, 1});
  const float phase = motion::progress(elem) * 2 * PI;

  float cx = elem.width() / 2;
  float cy = elem.height() / 2;
  float radius = std::min(cx, cy) * 0.6f;
  float dot_radius = radius * 0.2f;

  const int dot_count = 8;
  for (int i = 0; i < dot_count; i++) {
    float angle = i * 2 * PI / dot_count + phase;
    float x = cx + radius * std::cos(angle);
    float y = cy + radius * std::sin(angle);

    // Alpha based on position in animation
    float alpha_factor = (float(i) / dot_count);
    Color dot_color = color;
    dot_color.a = alpha_factor * color.a;

    commands.draw_circle(x, y, dot_radius, Paint::solid(dot_color),
                         Paint::none(), 0);
  }
}

void SpinnerWidget::render_bars(RenderCommandList& commands, const Element& elem) {
  const auto color = detail::control_ink(elem.computed_style(), {.23f, .51f, .96f, 1});
  const float phase = motion::progress(elem) * 2 * PI;

  float bar_width = elem.width() / 5;
  float bar_height = elem.height();
  float spacing = bar_width * 0.5f;

  const int bar_count = 3;
  float total_width = bar_count * bar_width + (bar_count - 1) * spacing;
  float start_x = (elem.width() - total_width) / 2;

  for (int i = 0; i < bar_count; i++) {
    // Phase offset for each bar
    float phase_offset = i * (2 * PI / bar_count);
    float scale = 0.5f + 0.5f * std::sin(phase + phase_offset);

    float x = start_x + i * (bar_width + spacing);
    float h = bar_height * (0.3f + 0.7f * scale);
    float y = (elem.height() - h) / 2;

    commands.draw_rect(x, y, bar_width, h, bar_width / 2, Paint::solid(color),
                       Paint::none(), 0);
  }
}

} // namespace gUIkits
