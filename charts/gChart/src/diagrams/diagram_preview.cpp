#include "diagram_preview.h"

#include <dotgraph/guikits_dotgraph.h>
#include <gUIkits/native_canvas_widget.h>
#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>

namespace gChart::diagrams {
namespace {

using namespace gUIkits;

struct Placement {
  float scale, x, y;
};

Placement fit(const Element &element, float width, float height) {
  const float scale = (std::min)(element.width() / width, element.height() / height);
  return {scale, (element.width() - width * scale) / 2.0f,
          (element.height() - height * scale) / 2.0f};
}

} // namespace

const gUIkits::Color Diagram::ink = Color::from_hex("#172947");
const gUIkits::Color Diagram::muted = Color::from_hex("#536587");
const gUIkits::Color Diagram::rule = Color::from_hex("#d0dbea");
const gUIkits::Color Diagram::accent = Color::from_hex("#3b60da");
const gUIkits::Color Diagram::surface = Color::from_hex("#e8eefb");

Color Diagram::series(std::size_t index) {
  static const Color palette[]{accent, Color::from_hex("#147f72"), Color::from_hex("#b85b18"),
                              Color::from_hex("#754ba8"), Color::from_hex("#b14b6a")};
  return palette[index % std::size(palette)];
}

Diagram::Diagram(Box &box, float width, float height)
    : commands(box.renderer_capabilities()), width(width), height(height), box_(box) {}

gUIkits::graphics::TextMetrics Diagram::measure(std::string_view label, float size, bool bold) const {
  gUIkits::graphics::TextMetrics result{};
  if (!label.empty() && !box_.measure_text(std::string(label), diagram_font, size, bold, result)) {
    result = {static_cast<float>(label.size()) * size * 0.55f, size};
  }
  return result;
}

void Diagram::text(std::string_view label, float x, float y, float size, Color color, bool bold) {
  if (!label.empty()) commands.draw_text(std::string(label), x, y, diagram_font, size, bold, color);
}

void Diagram::center(std::string_view label, float x, float y, float size, Color color, bool bold) {
  const auto metrics = measure(label, size, bold);
  text(label, x - metrics.width / 2, y - metrics.height / 2, size, color, bold);
}

void Diagram::rect(float x, float y, float w, float h, Color fill, Color border, float radius) {
  if (w <= 0 || h <= 0) return;
  commands.draw_rect(x, y, w, h, radius, Paint::solid(fill),
                     border.a > 0 ? Paint::solid(border) : Paint::none(),
                     border.a > 0 ? 1.0f : 0.0f);
}

void Diagram::line(float x1, float y1, float x2, float y2, Color color, float width) {
  commands.draw_line(x1, y1, x2, y2, Paint::solid(color), width);
}

void Diagram::arrow(float x1, float y1, float x2, float y2, Color color, bool dashed) {
  const float length = std::hypot(x2 - x1, y2 - y1);
  if (length <= 0.0f) return;
  const float dx = (x2 - x1) / length;
  const float dy = (y2 - y1) / length;
  if (dashed) {
    for (float start = 0; start < length; start += 10.0f) {
      const float end = (std::min)(length, start + 5.0f);
      line(x1 + start * dx, y1 + start * dy, x1 + end * dx, y1 + end * dy, color, 1.5f);
    }
  } else {
    line(x1, y1, x2, y2, color, 1.5f);
  }
  char path[144];
  gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
      x2, y2, x2 - 8 * dx - 4 * dy, y2 - 8 * dy + 4 * dx,
      x2 - 8 * dx + 4 * dy, y2 - 8 * dy - 4 * dx);
  commands.fill_path(path, Paint::solid(color));
}

Element *Diagram::mount() {
  if (commands.commands().empty()) throw std::runtime_error("No drawable Mermaid content");
  NativeCanvasWidget::Callbacks callbacks;
  callbacks.paint = [drawing = std::move(commands), w = width, h = height](
      const Element &element, RenderCommandList &commands) {
    if (element.width() <= 0 || element.height() <= 0) return;
    const auto placement = fit(element, w, h);
    commands.save();
    commands.clip_rect(0, 0, element.width(), element.height());
    commands.translate(placement.x, placement.y);
    commands.scale(placement.scale, placement.scale);
    commands.append(drawing);
    commands.restore();
  };
  return box_.create_widget<NativeCanvasWidget>("div", {}, std::move(callbacks));
}

Element *dot_preview(Box &box, std::string_view source, bool polyline) {
  dotgraph::GuiKitsDotGraphOptions options;
  options.width = diagram_width;
  options.height = diagram_height;
  options.font_family = diagram_font;
  options.routing_mode = polyline ? DG_ROUTE_POLYLINE : DG_ROUTE_ORTHOGONAL;
  const auto view = dotgraph::create_guikits_dotgraph(box, source, options);
  if (!view) throw std::runtime_error(view.error);
  view.root->add_class("fitted-dotgraph");

  NativeCanvasWidget::Callbacks callbacks;
  callbacks.paint = [](const Element &, RenderCommandList &) {};
  callbacks.frame = [content = view.root](float, Element &element) {
    if (element.width() <= 0 || element.height() <= 0) return;
    const auto placement = fit(element, diagram_width, diagram_height);
    content->set_custom_property("--diagram-scale", std::to_string(placement.scale));
    content->set_custom_property("--diagram-x", std::to_string(placement.x) + "px");
    content->set_custom_property("--diagram-y", std::to_string(placement.y) + "px");
  };
  auto *viewport = box.create_widget<NativeCanvasWidget>("div", {}, std::move(callbacks));
  viewport->append(view.root);
  return viewport;
}

} // namespace gChart::diagrams
