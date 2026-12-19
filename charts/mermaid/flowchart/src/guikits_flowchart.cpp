#include "flowchart/guikits_flowchart.h"
#include "flowchart_curve.h"

#include <gUIkits/box.h>
#include <gUIkits/element.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>
#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace mermaid::flowchart {
namespace {

using gUIkits::Color;
using gUIkits::Paint;
using gUIkits::RenderCommandList;

struct Text {
    std::string value;
    gUIkits::graphics::TextMetrics metrics;
    Point center;
};

struct PaintedNode {
    RenderedNode node;
    Text label;
};

struct PaintedEdge {
    std::string path;
    std::string arrow;
    Text label;
    Paint paint;
    float stroke_width;
};

struct Extents {
    double left, top, right, bottom;

    void include(Point p) {
        left = (std::min)(left, p.x);
        top = (std::min)(top, p.y);
        right = (std::max)(right, p.x);
        bottom = (std::max)(bottom, p.y);
    }
};

Point route_midpoint(const std::vector<Point>& route) {
    double length = 0.0;
    for (std::size_t i = 1; i < route.size(); ++i)
        length += std::hypot(route[i].x - route[i - 1].x, route[i].y - route[i - 1].y);

    double remaining = length / 2.0;
    for (std::size_t i = 1; i < route.size(); ++i) {
        const auto& a = route[i - 1];
        const auto& b = route[i];
        const double segment = std::hypot(b.x - a.x, b.y - a.y);
        if (segment > 0.0 && segment >= remaining) {
            const double t = remaining / segment;
            return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        }
        remaining -= segment;
    }
    return route.front();
}

void paint_node(RenderCommandList& commands, const RenderedNode& node,
                const Paint& fill, const Paint& border) {
    using gUIkits::graphics::format_svg_path;
    const float x = static_cast<float>(node.x);
    const float y = static_cast<float>(node.y);
    const float w = static_cast<float>(node.width);
    const float h = static_cast<float>(node.height);
    const float cx = x + w / 2.0f;
    const float cy = y + h / 2.0f;
    constexpr float stroke_width = 1.4f;
    switch (node.shape) {
    case FC_SHAPE_DIAMOND:
    case FC_SHAPE_RHOMBUS:
    case FC_SHAPE_HEXAGON: {
        char path[192];
        if (node.shape == FC_SHAPE_HEXAGON) {
            format_svg_path(path, sizeof(path),
                "M %.3f %.3f H %.3f L %.3f %.3f L %.3f %.3f H %.3f L %.3f %.3f Z",
                x + w / 4, y, x + w * 0.75f, x + w, cy,
                x + w * 0.75f, y + h, x + w / 4, x, cy);
        } else {
            format_svg_path(path, sizeof(path),
                "M %.3f %.3f L %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
                cx, y, x + w, cy, cx, y + h, x, cy);
        }
        commands.fill_path(path, fill);
        commands.stroke_path(path, border, stroke_width);
        break;
    }
    case FC_SHAPE_CIRCLE:
    case FC_SHAPE_DOUBLECIRCLE: {
        const float radius = (std::min)(w, h) / 2.0f;
        commands.draw_circle(cx, cy, radius, fill, border, stroke_width);
        if (node.shape == FC_SHAPE_DOUBLECIRCLE && radius > 4.0f)
            commands.draw_circle(cx, cy, radius - 4.0f, Paint::none(), border, stroke_width);
        break;
    }
    case FC_SHAPE_ELLIPSE:
        commands.draw_ellipse(cx, cy, w / 2, h / 2, fill, border, stroke_width);
        break;
    default:
        commands.draw_rect(x, y, w, h, node.shape == FC_SHAPE_STADIUM ? h / 2 : 6.0f,
                           fill, border, stroke_width);
        break;
    }
}

} // namespace

gUIkits::Element* create_guikits_flowchart(gUIkits::Box& box, const LayoutSnapshot& layout) {
    if (layout.nodes.empty()) throw std::invalid_argument("Flowchart has no nodes");
    const auto options = layout.options;
    const float font_size =
        (std::isfinite(options.font_size) && options.font_size > 0.0)
            ? static_cast<float>(options.font_size)
            : 14.0f;
    const float edge_font_size = font_size * 0.85f;
    const auto text_color = Color::from_hex(options.text_color.c_str());
    const auto border = Paint::solid(Color::from_hex(options.line_color.c_str()));
    const auto fill = Paint::solid(Color::from_hex(options.primary_color.c_str()));
    const auto label_fill = Paint::solid(Color::from_hex(options.background_color.c_str()));
    const auto& first = layout.nodes.front();
    Extents bounds{first.x, first.y, first.x, first.y};
    std::vector<PaintedNode> nodes;
    std::vector<PaintedEdge> edges;
    nodes.reserve(layout.nodes.size());
    edges.reserve(layout.edges.size());

    auto measure = [&](const std::string& value, float size, Point center) {
        Text text{value, {}, center};
        if (!box.measure_text(value, options.font_family, size, false, text.metrics)) {
            float cols = 0.0f;
            for (std::size_t bi = 0; bi < value.size();) {
                const unsigned char ch = static_cast<unsigned char>(value[bi]);
                if (ch < 0x80) { cols += 1.0f; bi += 1; }
                else if ((ch & 0xE0) == 0xC0) { cols += 1.0f; bi += 2; }
                else if ((ch & 0xF0) == 0xE0) { cols += 1.85f; bi += 3; }
                else { cols += 1.85f; bi += 4; }
            }
            text.metrics = {cols * size * 0.55f, size};
        }
        return text;
    };
    auto parse_css_color = [](const std::string& raw) -> Color {
        std::string lower;
        lower.reserve(raw.size());
        for (unsigned char c : raw) {
            if (c >= 'A' && c <= 'Z') lower.push_back(static_cast<char>(c - 'A' + 'a'));
            else if (c != ' ' && c != '\t') lower.push_back(static_cast<char>(c));
        }
        if (lower.empty()) return Color::from_hex("#333333");
        if (lower[0] == '#') return Color::from_hex(lower.c_str());
        static const std::pair<const char*, const char*> kNamedColors[] = {
            {"black", "#000000"}, {"white", "#ffffff"}, {"red", "#ff0000"},
            {"green", "#008000"}, {"lime", "#00ff00"}, {"blue", "#0000ff"},
            {"yellow", "#ffff00"}, {"cyan", "#00ffff"}, {"aqua", "#00ffff"},
            {"magenta", "#ff00ff"}, {"fuchsia", "#ff00ff"}, {"orange", "#ffa500"},
            {"purple", "#800080"}, {"pink", "#ffc0cb"}, {"brown", "#a52a2a"},
            {"gray", "#808080"}, {"grey", "#808080"}, {"silver", "#c0c0c0"},
            {"darkgray", "#a9a9a9"}, {"darkgrey", "#a9a9a9"}, {"lightgray", "#d3d3d3"},
            {"lightgrey", "#d3d3d3"}, {"navy", "#000080"}, {"teal", "#008080"},
            {"olive", "#808000"}, {"maroon", "#800000"}, {"coral", "#ff7f50"},
            {"crimson", "#dc143c"}, {"gold", "#ffd700"}, {"indigo", "#4b0082"},
            {"salmon", "#fa8072"}, {"tomato", "#ff6347"}, {"violet", "#ee82ee"},
            {"darkred", "#8b0000"}, {"darkgreen", "#006400"}, {"darkblue", "#00008b"},
            {"steelblue", "#4682b4"}, {"slategray", "#708090"}, {"slategrey", "#708090"},
            {"rebeccapurple", "#663399"}, {"transparent", "#00000000"}
        };
        for (const auto& [name, hex] : kNamedColors) {
            if (lower == name) return Color::from_hex(hex);
        }
        return Color::from_hex(lower.c_str());
    };
    for (const auto& node : layout.nodes) {
        bounds.include({node.x, node.y});
        bounds.include({node.x + node.width, node.y + node.height});
        nodes.push_back({node, measure(node.text, font_size,
                                      {node.x + node.width / 2, node.y + node.height / 2})});
    }
    for (const auto& edge : layout.edges) {
        if (edge.points.size() < 2) continue;
        const auto route = curve::interpolate(edge.points, edge.curve);
        if (!edge.curve.empty() && edge.curve != "linear")
            curve::check_obstacles(route, layout.nodes);
        PaintedEdge drawing;
        drawing.paint = edge.stroke.empty() ? border : Paint::solid(parse_css_color(edge.stroke));
        drawing.stroke_width = static_cast<float>(edge.stroke_width < 0.0 ? options.line_width : edge.stroke_width);
        char segment[192];
        Point previous = edge.points.front();
        Point tip = previous;
        for (const auto& c : route) {
            drawing.path += c.kind;
            for (std::size_t i = 0; i < c.size(); ++i) {
                const auto p = c.points[i];
                bounds.include(p);
                gUIkits::graphics::format_svg_path(segment, sizeof(segment), " %.3f %.3f", p.x, p.y);
                drawing.path += segment;
                if (p.x != tip.x || p.y != tip.y) {
                    previous = tip;
                    tip = p;
                }
            }
        }
        const double dx = tip.x - previous.x;
        const double dy = tip.y - previous.y;
        if (dx * dx + dy * dy > 1e-6) {
            const double angle = std::atan2(dy, dx);
            constexpr double arrow_length = 9.0;
            constexpr double arrow_angle = 0.48;
            gUIkits::graphics::format_svg_path(segment, sizeof(segment), "M %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
                tip.x, tip.y,
                tip.x - arrow_length * std::cos(angle + arrow_angle),
                tip.y - arrow_length * std::sin(angle + arrow_angle),
                tip.x - arrow_length * std::cos(angle - arrow_angle),
                tip.y - arrow_length * std::sin(angle - arrow_angle));
            drawing.arrow = segment;
        }
        if (!edge.label.empty()) {
            drawing.label = measure(edge.label, edge_font_size, route_midpoint(edge.points));
            const auto& label = drawing.label;
            bounds.include({label.center.x - label.metrics.width / 2 - 5, label.center.y - label.metrics.height / 2 - 3});
            bounds.include({label.center.x + label.metrics.width / 2 + 5, label.center.y + label.metrics.height / 2 + 3});
        }
        edges.push_back(std::move(drawing));
    }

    gUIkits::NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [bounds, nodes = std::move(nodes), edges = std::move(edges),
                      family = options.font_family, font_size, edge_font_size,
                      text_color, border, fill, label_fill](
                          const gUIkits::Element& element, RenderCommandList& commands) {
        constexpr float margin = 16.0f;
        const float width = static_cast<float>(bounds.right - bounds.left);
        const float height = static_cast<float>(bounds.bottom - bounds.top);
        if (element.width() <= 2 * margin || element.height() <= 2 * margin || width <= 0 || height <= 0) return;
        const float scale = (std::min)((element.width() - 2 * margin) / width,
                                       (element.height() - 2 * margin) / height);
        commands.save();
        commands.clip_rect(0, 0, element.width(), element.height());
        commands.translate((element.width() - width * scale) / 2 - static_cast<float>(bounds.left) * scale,
                           (element.height() - height * scale) / 2 - static_cast<float>(bounds.top) * scale);
        commands.scale(scale, scale);
        for (const auto& edge : edges) {
            commands.stroke_path(edge.path, edge.paint, edge.stroke_width);
            if (!edge.arrow.empty()) {
                commands.fill_path(edge.arrow, edge.paint);
            }
        }
        auto draw_label = [&](const Text& label, float size, bool background) {
            if (label.value.empty()) return;
            const float x = static_cast<float>(label.center.x) - label.metrics.width / 2;
            const float y = static_cast<float>(label.center.y) - label.metrics.height / 2;
            if (background)
                commands.draw_rect(x - 5, y - 3, label.metrics.width + 10, label.metrics.height + 6,
                                   4, label_fill, Paint::none(), 0);
            commands.draw_text(label.value, x, y, family, size, false, text_color);
        };
        for (const auto& edge : edges) draw_label(edge.label, edge_font_size, true);
        for (const auto& node : nodes) {
            paint_node(commands, node.node, fill, border);
            draw_label(node.label, font_size, false);
        }
        commands.restore();
    };
    return box.create_widget<gUIkits::NativeCanvasWidget>("div", {}, std::move(callbacks));
}

} // namespace mermaid::flowchart
