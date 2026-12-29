#include "diagram_preview.h"

#include <dotgraph/dotgraph_parser_wrapper.h>
#include <dotgraph/guikits_dotgraph.h>
#include <dotgraph_renderer.h>
#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <sstream>

namespace gChart::diagrams {
namespace {

using namespace gUIkits;

Color parse_dot_color(const std::string &raw, Color fallback) {
  if (raw.empty()) return fallback;
  if (raw.front() == '#') {
    return Color::from_hex(raw.c_str());
  }
  return fallback;
}

void measure_dot_text(const Box *box, const std::string &part, const std::string &font,
                      float font_size, gUIkits::graphics::TextMetrics &line) {
  if (box && box->measure_text(part, font, font_size, false, line)) return;
  float visual_cols = 0.0f;
  for (std::size_t bi = 0; bi < part.size();) {
    const unsigned char ch = static_cast<unsigned char>(part[bi]);
    if (ch < 0x80) { visual_cols += 1.0f; bi += 1; }
    else if ((ch & 0xE0) == 0xC0) { visual_cols += 1.0f; bi += 2; }
    else if ((ch & 0xF0) == 0xE0) { visual_cols += 1.85f; bi += 3; }
    else { visual_cols += 1.85f; bi += 4; }
  }
  line = {visual_cols * font_size * 0.55f, font_size};
}

void draw_dot_shape(RenderCommandList &commands, const dotgraph::RenderedNode &node,
                    float ox, float oy, Paint fill, Paint border, float stroke_w) {
  const float x = static_cast<float>(node.x) + ox;
  const float y = static_cast<float>(node.y) + oy;
  const float w = static_cast<float>(node.width);
  const float h = static_cast<float>(node.height);
  const float cx = x + w * 0.5f;
  const float cy = y + h * 0.5f;

  using gUIkits::graphics::format_svg_path;
  switch (node.shape) {
    case DG_SHAPE_ELLIPSE:
      commands.draw_ellipse(cx, cy, w * 0.5f, h * 0.5f, fill, border, stroke_w);
      break;
    case DG_SHAPE_CIRCLE:
    case DG_SHAPE_DOUBLECIRCLE: {
      const float r = (std::min)(w, h) * 0.5f;
      commands.draw_circle(cx, cy, r, fill, border, stroke_w);
      if (node.shape == DG_SHAPE_DOUBLECIRCLE && r > 4.0f) {
        commands.draw_circle(cx, cy, r - 4.0f, Paint::none(), border, stroke_w);
      }
      break;
    }
    case DG_SHAPE_DIAMOND: {
      char path[192];
      format_svg_path(path, sizeof(path),
                      "M %.3f %.3f L %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
                      cx, y, x + w, cy, cx, y + h, x, cy);
      commands.fill_path(path, fill);
      commands.stroke_path(path, border, stroke_w);
      break;
    }
    case DG_SHAPE_TRIANGLE: {
      char path[160];
      format_svg_path(path, sizeof(path),
                      "M %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
                      cx, y, x + w, y + h, x, y + h);
      commands.fill_path(path, fill);
      commands.stroke_path(path, border, stroke_w);
      break;
    }
    case DG_SHAPE_PARALLELOGRAM: {
      const float skew = w * 0.14f;
      char path[192];
      format_svg_path(path, sizeof(path),
                      "M %.3f %.3f L %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
                      x + skew, y, x + w, y, x + w - skew, y + h, x, y + h);
      commands.fill_path(path, fill);
      commands.stroke_path(path, border, stroke_w);
      break;
    }
    default: {
      const float radius = node.shape == DG_SHAPE_RECORD ? 3.0f : 7.0f;
      commands.draw_rect(x, y, w, h, radius, fill, border, stroke_w);
      break;
    }
  }
}

void draw_multiline_label(Diagram &view, const std::string &label,
                          float cx, float cy, float font_size, Color color) {
  if (label.empty()) return;
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (true) {
    const auto nl = label.find('\n', start);
    if (nl == std::string::npos) {
      lines.push_back(label.substr(start));
      break;
    }
    lines.push_back(label.substr(start, nl - start));
    start = nl + 1;
  }
  const float line_h = font_size * 1.25f;
  const float total_h = line_h * static_cast<float>(lines.size());
  float y = cy - total_h * 0.5f + line_h * 0.5f;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    view.center(lines[i], cx, y, font_size, color, i == 0 && lines.size() > 1);
    y += line_h;
  }
}

} // namespace

Diagram::Diagram(const Box *box, const charts::ui::ChartThemeTokens &theme,
                 float width, float height)
    : commands(box ? box->renderer_capabilities() : gUIkits::graphics::RendererCapabilities{}),
      width(width),
      height(height),
      box_(box),
      theme_(theme) {}

gUIkits::graphics::TextMetrics Diagram::measure(std::string_view label, float size, bool bold) const {
  gUIkits::graphics::TextMetrics result{};
  const std::string &font = theme_.font_family.empty() ? std::string(diagram_font) : theme_.font_family;
  if (!label.empty() &&
      (!box_ || !box_->measure_text(std::string(label), font, size, bold, result))) {
    result = {static_cast<float>(label.size()) * size * 0.55f, size};
  }
  return result;
}

void Diagram::text(std::string_view label, float x, float y, float size, Color color, bool bold) {
  if (label.empty()) return;
  const Color c = (color.a <= 0.0f) ? theme_.ink : color;
  const std::string &font = theme_.font_family.empty() ? std::string(diagram_font) : theme_.font_family;
  commands.draw_text(std::string(label), x, y, font, size, bold, c);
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
  const Color c = (color.a <= 0.0f) ? theme_.border : color;
  commands.draw_line(x1, y1, x2, y2, Paint::solid(c), width);
}

void Diagram::arrow(float x1, float y1, float x2, float y2, Color color, bool dashed) {
  const Color c = (color.a <= 0.0f) ? theme_.accent : color;
  const float length = std::hypot(x2 - x1, y2 - y1);
  if (length <= 0.0f) return;
  const float dx = (x2 - x1) / length;
  const float dy = (y2 - y1) / length;
  if (dashed) {
    for (float start = 0; start < length; start += 10.0f) {
      const float end = (std::min)(length, start + 5.0f);
      line(x1 + start * dx, y1 + start * dy, x1 + end * dx, y1 + end * dy, c, 1.5f);
    }
  } else {
    line(x1, y1, x2, y2, c, 1.5f);
  }
  char path[144];
  gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
      x2, y2, x2 - 8 * dx - 4 * dy, y2 - 8 * dy + 4 * dx,
      x2 - 8 * dx + 4 * dy, y2 - 8 * dy - 4 * dx);
  commands.fill_path(path, Paint::solid(c));
}

void Diagram::hit_box(std::string id, std::string group, std::string label,
                      float x, float y, float w, float h, double value) {
  if (id.empty() || w <= 0.0f || h <= 0.0f) return;
  regions.push_back({std::move(id), std::move(group), std::move(label), value, x, y, w, h});
}

DiagramScene Diagram::finish() {
  if (commands.commands().empty()) {
    throw std::runtime_error("No drawable diagram content");
  }
  DiagramScene scene(box_ ? box_->renderer_capabilities() : gUIkits::graphics::RendererCapabilities{},
                     width, height);
  scene.commands = std::move(commands);
  scene.regions = std::move(regions);
  return scene;
}

DiagramScene build_dot_scene(const Box *box, std::string_view source,
                             const charts::ui::ChartThemeTokens &theme,
                             bool polyline,
                             std::string_view strip_id_prefix) {
  if (source.size() > DOTGRAPH_MAX_INPUT_BYTES) {
    throw std::runtime_error("DOT input exceeds DOTGRAPH_MAX_INPUT_BYTES");
  }
  if (source.find('\0') != std::string_view::npos) {
    throw std::runtime_error("DOT input contains embedded NUL byte");
  }
  const std::string terminated(source);
  std::unique_ptr<DotGraphDiagram, decltype(&dotgraph_diagram_free)> diagram(
      dotgraph_parse(terminated.c_str()), &dotgraph_diagram_free);
  if (!diagram) {
    throw std::runtime_error(dotgraph_get_last_error());
  }

  diagram->routing_mode = polyline ? DG_ROUTE_POLYLINE : DG_ROUTE_ORTHOGONAL;
  const float font_size = 13.0f;
  const std::string &font = theme.font_family.empty() ? std::string(diagram_font) : theme.font_family;

  for (DotGraphNode *node = diagram->nodes; node; node = node->next) {
    const std::string label = dotgraph::dot_node_label(*node, diagram->node_defaults);
    const auto shape = dotgraph::dot_node_shape(*node, diagram->node_defaults);
    gUIkits::graphics::TextMetrics metrics{};
    const char sep = shape == DG_SHAPE_RECORD ? '|' : '\n';
    std::size_t start = 0;
    std::size_t end;
    do {
      end = label.find(sep, start);
      const auto part = label.substr(start, end - start);
      gUIkits::graphics::TextMetrics line{};
      measure_dot_text(box, part, font, font_size, line);
      if (shape == DG_SHAPE_RECORD) {
        metrics.width = (std::max)(metrics.width, line.width);
        metrics.height = (std::max)(metrics.height, line.height);
      } else {
        metrics.width = (std::max)(metrics.width, line.width);
        metrics.height += line.height;
      }
      start = end + 1;
    } while (end != std::string::npos);

    float w = metrics.width + 24.0f;
    float h = metrics.height + 14.0f;
    switch (shape) {
      case DG_SHAPE_RECORD:
        w *= static_cast<float>(1 + std::count(label.begin(), label.end(), '|'));
        break;
      case DG_SHAPE_CIRCLE:
      case DG_SHAPE_DOUBLECIRCLE:
        w = h = (std::max)(w, h) + (shape == DG_SHAPE_DOUBLECIRCLE ? 10.0f : 0.0f);
        break;
      case DG_SHAPE_DIAMOND:
        w *= 1.55f; h *= 1.55f;
        break;
      case DG_SHAPE_TRIANGLE:
        w *= 1.65f; h *= 1.85f;
        break;
      case DG_SHAPE_CYLINDER:
        h *= 1.7f;
        break;
      case DG_SHAPE_PARALLELOGRAM:
        w *= 1.2f;
        break;
      case DG_SHAPE_COMPONENT:
        w *= 1.3f;
        break;
      default:
        break;
    }
    dotgraph_set_node_size(diagram.get(), node->id, w, h);
  }

  dotgraph::DotGraphRenderer renderer;
  const auto snapshot = renderer.layout(diagram.get());

  double min_x = std::numeric_limits<double>::infinity();
  double min_y = std::numeric_limits<double>::infinity();
  double max_x = -std::numeric_limits<double>::infinity();
  double max_y = -std::numeric_limits<double>::infinity();
  auto include_pt = [&](double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    min_x = (std::min)(min_x, x);
    min_y = (std::min)(min_y, y);
    max_x = (std::max)(max_x, x);
    max_y = (std::max)(max_y, y);
  };
  for (const auto &c : snapshot.clusters) {
    include_pt(c.x, c.y);
    include_pt(c.x + c.width, c.y + c.height);
  }
  for (const auto &n : snapshot.nodes) {
    include_pt(n.x, n.y);
    include_pt(n.x + n.width, n.y + n.height);
  }
  for (const auto &e : snapshot.edges) {
    for (const auto &p : e.points) include_pt(p.x, p.y);
  }
  if (!std::isfinite(min_x)) {
    min_x = min_y = 0.0;
    max_x = diagram_width;
    max_y = diagram_height;
  }

  constexpr float pad = 24.0f;
  const float ox = pad - static_cast<float>(min_x);
  const float oy = pad - static_cast<float>(min_y);
  const float canvas_w = (std::max)(120.0f, static_cast<float>(max_x - min_x) + pad * 2.0f);
  const float canvas_h = (std::max)(80.0f, static_cast<float>(max_y - min_y) + pad * 2.0f);

  Diagram view(box, theme, canvas_w, canvas_h);

  // 1. Clusters
  for (const auto &cluster : snapshot.clusters) {
    Color cfill = theme.surface;
    cfill.a = theme.is_dark ? 0.35f : 0.45f;
    const Color cborder = parse_dot_color(cluster.color, theme.border);
    view.rect(static_cast<float>(cluster.x) + ox, static_cast<float>(cluster.y) + oy,
              static_cast<float>(cluster.width), static_cast<float>(cluster.height),
              cfill, cborder, 10.0f);
    if (!cluster.label.empty()) {
      view.text(cluster.label, static_cast<float>(cluster.x) + ox + 10.0f,
                static_cast<float>(cluster.y) + oy + 8.0f, 12.0f, theme.muted, true);
    }
  }

  // 2. Edges
  for (const auto &edge : snapshot.edges) {
    if (edge.points.size() < 2) continue;
    const Color ecolor = parse_dot_color(edge.color, theme.muted);
    const bool dashed = edge.style.find("dashed") != std::string::npos ||
                        edge.style.find("dotted") != std::string::npos;
    for (std::size_t i = 1; i + 1 < edge.points.size(); ++i) {
      view.line(static_cast<float>(edge.points[i - 1].x) + ox,
                static_cast<float>(edge.points[i - 1].y) + oy,
                static_cast<float>(edge.points[i].x) + ox,
                static_cast<float>(edge.points[i].y) + oy,
                ecolor, 1.5f);
    }
    const auto &p0 = edge.points[edge.points.size() - 2];
    const auto &p1 = edge.points.back();
    if (edge.directed) {
      view.arrow(static_cast<float>(p0.x) + ox, static_cast<float>(p0.y) + oy,
                 static_cast<float>(p1.x) + ox, static_cast<float>(p1.y) + oy,
                 ecolor, dashed);
    } else {
      view.line(static_cast<float>(p0.x) + ox, static_cast<float>(p0.y) + oy,
                static_cast<float>(p1.x) + ox, static_cast<float>(p1.y) + oy,
                ecolor, 1.5f);
    }
    if (!edge.label.empty()) {
      const auto &mid = edge.points[edge.points.size() / 2];
      const auto m = view.measure(edge.label, 11.5f);
      const float lx = static_cast<float>(mid.x) + ox;
      const float ly = static_cast<float>(mid.y) + oy - 10.0f;
      view.rect(lx - m.width * 0.5f - 4.0f, ly - m.height * 0.5f - 2.0f,
                m.width + 8.0f, m.height + 4.0f, theme.background, Color::Transparent, 3.0f);
      view.center(edge.label, lx, ly, 11.5f, theme.muted);
    }
  }

  // 3. Nodes + semantic hit regions
  for (const auto &node : snapshot.nodes) {
    // Only honor explicit non-default DOT fillcolor when light mode or user-authored.
    const bool use_explicit_fill = !node.fillcolor.empty() && strip_id_prefix.empty();
    const Color nfill = use_explicit_fill ? parse_dot_color(node.fillcolor, theme.surface) : theme.surface;
    const Color nborder = (!node.color.empty() && strip_id_prefix.empty())
                              ? parse_dot_color(node.color, theme.border)
                              : theme.border;
    const Color ntext = (!node.fontcolor.empty() && strip_id_prefix.empty())
                            ? parse_dot_color(node.fontcolor, theme.ink)
                            : theme.ink;
    draw_dot_shape(view.commands, node, ox, oy, Paint::solid(nfill), Paint::solid(nborder), 1.4f);

    const float nx = static_cast<float>(node.x) + ox;
    const float ny = static_cast<float>(node.y) + oy;
    const float nw = static_cast<float>(node.width);
    const float nh = static_cast<float>(node.height);
    const std::string display = node.label.empty() ? node.id : node.label;
    draw_multiline_label(view, display, nx + nw * 0.5f, ny + nh * 0.5f, font_size, ntext);

    std::string clean_id = node.id;
    if (!strip_id_prefix.empty() && clean_id.rfind(strip_id_prefix, 0) == 0) {
      clean_id.erase(0, strip_id_prefix.size());
    }
    view.hit_box(clean_id, "node", display, nx, ny, nw, nh);
  }

  return view.finish();
}

} // namespace gChart::diagrams
