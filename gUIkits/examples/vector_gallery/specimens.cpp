#include "specimens.h"

#include <graphics/geometry.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace vector_gallery {
namespace {

struct Specimen {
  const char *id;
  gUIkits::graphics::Geometry geometry;
  const char *fill;
  const char *stroke = "none";
  float stroke_width = 2.5f;
  int center_x = 0;
  int center_y = 0;
  gUIkits::graphics::RoughOptions rough = gUIkits::graphics::RoughOptions::disabled();
};

// The IDs pair the legacy geometries with the HTML captions. The viewport
// centers the point-based primitives without changing their geometry.
const Specimen shapes[] = {
    {"rectangle", gUIkits::graphics::RectData{60, 50, 8}, "#ff6b6b", "none", 0, 30, 25},
    {"circle", gUIkits::graphics::CircleData{30}, "#4ecdc4"},
    {"ellipse", gUIkits::graphics::EllipseData{40, 25}, "#ffe66d"},
    {"line", gUIkits::graphics::LineData{55, 40}, "none", "#c183ff", 3, 27, 20},
    {"triangle", gUIkits::graphics::PolygonData{3, 30}, "#06b6d4"},
    {"pentagon", gUIkits::graphics::PolygonData{5, 30}, "#a78bfa"},
    {"hexagon", gUIkits::graphics::PolygonData{6, 30}, "#ec4899"},
    {"octagon", gUIkits::graphics::PolygonData{8, 30}, "#f97316"},
    {"five-point-star", gUIkits::graphics::StarData{5, 30, 12}, "#fbbf24"},
    {"six-point-star", gUIkits::graphics::StarData{6, 30, 15}, "#22c55e"},
    {"eight-point-star", gUIkits::graphics::StarData{8, 30, 18}, "#60a5fa"},
    {"ring", gUIkits::graphics::RingData{30, 18}, "#ef4444"},
    {"path-right", gUIkits::graphics::PathData{"M 0 0 L 40 25 L 0 50 Z"}, "#10b981", "none", 0, 20, 25},
    {"path-left", gUIkits::graphics::PathData{"M 40 0 L 0 25 L 40 50 Z"}, "#f59e0b", "none", 0, 20, 25},
    {"path-up", gUIkits::graphics::PathData{"M 25 0 L 50 50 L 0 50 Z"}, "#818cf8", "none", 0, 25, 25},
    {"path-down", gUIkits::graphics::PathData{"M 0 0 L 50 0 L 25 50 Z"}, "#ec4899", "none", 0, 25, 25},
    {"rectangle-stroke", gUIkits::graphics::RectData{50, 40}, "none", "#ff6b6b", 3, 25, 20},
    {"circle-stroke", gUIkits::graphics::CircleData{25}, "none", "#4ecdc4", 3},
    {"fill-and-stroke", gUIkits::graphics::PolygonData{6, 28}, "#ffe66d", "#f97316", 3},
    {"rounded-rectangle", gUIkits::graphics::RectData{55, 40, 12}, "#a855f7", "none", 0, 27, 20},
    {"rough-rectangle", gUIkits::graphics::RectData{50, 40}, "#ff6b6b", "#ff6b6b", 2, 25, 20, {2, 1, 2, 42}},
    {"hachure", gUIkits::graphics::CircleData{25}, "#4ecdc4", "#4ecdc4", 2, 0, 0,
     {2.5f, 1, 2, 123, gUIkits::graphics::RoughFillStyle::Hachure}},
    {"crosshatch", gUIkits::graphics::PolygonData{6, 28}, "#ffe66d", "#ffe66d", 2, 0, 0,
     {3, 1, 2, 456, gUIkits::graphics::RoughFillStyle::CrossHatch}},
    {"rough-star", gUIkits::graphics::StarData{5, 28, 12}, "#fbbf24", "#f97316", 2, 0, 0, {2, 1, 2, 789}},
    {"horizontal-line", gUIkits::graphics::LineData{55, 0}, "none", "#06b6d4", 3, 27, 0},
    {"vertical-line", gUIkits::graphics::LineData{0, 45}, "none", "#a78bfa", 3, 0, 22},
    {"diagonal-line", gUIkits::graphics::LineData{45, 45}, "none", "#ec4899", 3, 22, 22},
    {"rough-line", gUIkits::graphics::LineData{55, 5}, "none", "#22c55e", 2, 27, 2, {2, 1, 2, 999}},
    {"sketch-circle", gUIkits::graphics::CircleData{40}, "none", "#7ca9ff"},
    {"sketch-ellipse", gUIkits::graphics::EllipseData{50, 35}, "#f5cb75", "#e2aa48"},
    {"sketch-rectangle", gUIkits::graphics::RectData{90, 65, 8}, "#f4acac", "#ef7777", 2.5f, 45, 32},
    {"sketch-triangle", gUIkits::graphics::PolygonData{3, 45}, "#a4dfa4", "#61cc86"},
    {"sketch-pentagon", gUIkits::graphics::PolygonData{5, 40}, "#e3b0e3", "#ca8edc"},
    {"sketch-hexagon", gUIkits::graphics::PolygonData{6, 40}, "#a8e9e9", "#61c9cf"},
    {"sketch-star", gUIkits::graphics::StarData{5, 50, 20}, "#ffe694", "#e8c34d"},
    {"sketch-ring", gUIkits::graphics::RingData{45, 25}, "#a8a4dc", "#8d86d6"},
    {"sketch-line", gUIkits::graphics::LineData{80, 60}, "none", "#bdc7da", 3, 40, 30},
};

gUIkits::graphics::RoughOptions rough_options(RoughStyle style) {
  auto options = gUIkits::graphics::RoughOptions::very_rough();
  switch (style) {
    case RoughStyle::Sketch: options = gUIkits::graphics::RoughOptions::sketch(); break;
    case RoughStyle::Rough: options = gUIkits::graphics::RoughOptions::rough(); break;
    case RoughStyle::VeryRough: options.fill_style = gUIkits::graphics::RoughFillStyle::Hachure; break;
    case RoughStyle::CrossHatch: break;
  }
  options.seed = 42;
  return options;
}

void append_path(std::string &svg, const std::string &path, std::string_view fill,
                 std::string_view stroke, float width) {
  svg += "<path d=\"" + path + "\" fill=\"";
  svg += fill;
  svg += "\" fill-rule=\"evenodd\" stroke=\"";
  svg += stroke;
  svg += "\" stroke-width=\"" + std::to_string(width) + "\"/>";
}

class VectorSample final : public gUIkits::Widget {
public:
  explicit VectorSample(const Specimen &specimen) : specimen_(specimen) {
    set_rough(specimen.rough);
  }

  void set_rough(const gUIkits::graphics::RoughOptions &options) {
    svg_ = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"128\" height=\"128\" viewBox=\"" +
           std::to_string(specimen_.center_x - 64) + " " +
           std::to_string(specimen_.center_y - 64) +
           " 128 128\" stroke-linecap=\"round\" stroke-linejoin=\"round\">";
    const bool filled = std::string_view(specimen_.fill) != "none";
    if (options.roughness <= 0) {
      append_path(svg_, gUIkits::graphics::geometry_to_path(specimen_.geometry), specimen_.fill,
                  specimen_.stroke, specimen_.stroke_width);
    } else {
      if (filled) {
        const auto hatch = gUIkits::graphics::geometry_to_fill_path(specimen_.geometry, options);
        if (hatch.empty()) {
          append_path(svg_, gUIkits::graphics::geometry_to_path(specimen_.geometry), specimen_.fill, "none", 0);
        } else {
          append_path(svg_, hatch, "none", specimen_.fill, options.fill_weight);
        }
      }
      append_path(svg_, gUIkits::graphics::geometry_to_path(specimen_.geometry, options), "none",
                  specimen_.stroke, specimen_.stroke_width);
    }
    svg_ += "</svg>";
  }

  void emit_render_commands(const gUIkits::Element &element,
                            gUIkits::RenderCommandList &commands) override {
    commands.draw_svg_data(svg_, 0, 0, element.width(), element.height());
  }

  const char *type_name() const override { return "VectorSample"; }

private:
  const Specimen &specimen_;
  std::string svg_;
};

} // namespace

gUIkits::WidgetRegistryError register_specimens(gUIkits::WidgetRegistry &registry) {
  return registry.register_widget("vector-sample", [](const gUIkits::UiNodeDefinition &node) {
    const auto *found = std::find_if(std::begin(shapes), std::end(shapes), [&](const Specimen &sample) {
      return node.id == sample.id;
    });
    if (found == std::end(shapes)) {
      throw std::runtime_error("Unknown vector specimen " + node.id);
    }
    return std::make_unique<VectorSample>(*found);
  }, gUIkits::UiContentModel::Empty);
}

void set_rough_style(gUIkits::Box &box, RoughStyle style) {
  const auto options = rough_options(style);
  for (auto *sample : box.query_selector_all("#rough vector-sample")) {
    static_cast<VectorSample &>(*sample->widget).set_rough(options);
    sample->mark_paint_dirty();
  }
}

} // namespace vector_gallery
