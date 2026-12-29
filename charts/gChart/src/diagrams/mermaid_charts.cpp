#include "diagram_preview.h"

#include <graphics/svg_path_format.h>
#include <quadrant/quadrant_ast.h>
#include <sankey/sankey_ast.h>
#include <xychart/xychart_ast.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_map>

extern "C" {
QuadrantDiagram *quadrant_parse(const char *);
SankeyDiagram *sankey_parse(const char *);
XYDiagram *xychart_parse(const char *);
}

namespace gChart::diagrams {
namespace {

using namespace gUIkits;
const char *value(const char *text) { return text ? text : ""; }

std::string number(double value) {
  std::ostringstream text;
  text.imbue(std::locale::classic());
  text.precision(5);
  text << value;
  return text.str();
}

DiagramScene quadrant(const Box *box, const Source &sample,
                      const charts::ui::ChartThemeTokens &theme) {
  const auto chart = parse_mermaid<quadrant_parse, quadrant_free_diagram>(sample);
  Diagram view(box, theme);
  constexpr float left = 105, top = 55, width = 540, height = 300;
  const char *quadrants[]{value(chart->quadrant2Text), value(chart->quadrant1Text),
                          value(chart->quadrant3Text), value(chart->quadrant4Text)};
  Color muted_fill = view.card();
  view.center(value(chart->title), view.width / 2, 26, 18, view.ink(), true);
  for (int i = 0; i < 4; ++i) {
    const float x = left + (i % 2) * width / 2;
    const float y = top + (i / 2) * height / 2;
    view.rect(x, y, width / 2, height / 2, i == 1 ? view.surface() : muted_fill, view.rule(), 0);
    view.text(quadrants[i], x + 10, y + 10, 13, view.muted(), true);
  }
  view.center(value(chart->xAxisLeft), left + width * 0.25f, top + height + 18, 13, view.muted());
  view.center(value(chart->xAxisRight), left + width * 0.75f, top + height + 18, 13, view.muted());
  view.center(value(chart->yAxisTop), left / 2, top + height * 0.25f, 12, view.muted());
  view.center(value(chart->yAxisBottom), left / 2, top + height * 0.75f, 12, view.muted());
  for (auto *point = chart->points; point; point = point->next) {
    const float x = left + width * static_cast<float>(std::clamp(point->x, 0.0, 1.0));
    const float y = top + height * static_cast<float>(1 - std::clamp(point->y, 0.0, 1.0));
    view.commands.draw_circle(x, y, 5, Paint::solid(view.accent()), Paint::solid(view.card()), 1);
    const std::string label = value(point->text);
    const auto measure = view.measure(label, 13);
    const float text_x = x + measure.width + 8 > left + width ? x - 8 - measure.width : x + 8;
    view.text(label, text_x, std::clamp(y - 8, top + 4, top + height - 16), 13, view.ink());
    view.hit_box(label, "point", label, x - 9, y - 9, 18, 18, point->y);
  }
  return view.finish();
}

DiagramScene xychart(const Box *box, const Source &sample,
                     const charts::ui::ChartThemeTokens &theme) {
  const auto chart = parse_mermaid<xychart_parse, xychart_free_diagram>(sample);
  int count = 0, bar_series = 0;
  double minimum = 0.0, maximum = 0.0;
  for (auto *series = chart->series; series; series = series->next) {
    count = (std::max)(count, series->data.count);
    if (series->type == XY_SERIES_BAR) ++bar_series;
    for (int i = 0; i < series->data.count; ++i) {
      minimum = (std::min)(minimum, series->data.items[i]);
      maximum = (std::max)(maximum, series->data.items[i]);
    }
  }
  if (count == 0) throw std::runtime_error("XY chart has no values");
  if (chart->yAxis.has_range) {
    minimum = chart->yAxis.range_min;
    maximum = chart->yAxis.range_max;
  }
  if (!(maximum > minimum)) maximum = minimum + 1.0;
  Diagram view(box, theme);
  const bool horizontal = chart->orientation == XY_ORIENTATION_HORIZONTAL;
  constexpr float left = 84, right = 705, top = 65, bottom = 341;
  const float band = horizontal ? (bottom - top) / count : (right - left) / count;
  const auto coordinate = [&](double y) {
    const auto t = static_cast<float>((std::clamp(y, minimum, maximum) - minimum) / (maximum - minimum));
    return horizontal ? left + (right - left) * t : bottom - (bottom - top) * t;
  };
  const float baseline = coordinate(0.0);
  view.center(value(chart->title), view.width / 2, 25, 18, view.ink(), true);
  view.text(value(chart->yAxis.title), left, 42, 12, view.muted());
  for (int i = 0; i <= 5; ++i) {
    const double val = minimum + (maximum - minimum) * i / 5.0;
    const float pos = coordinate(val);
    if (horizontal) {
      view.line(pos, top, pos, bottom);
      view.center(number(val), pos, bottom + 16, 12, view.muted());
    } else {
      view.line(left, pos, right, pos);
      view.center(number(val), left - 35, pos, 12, view.muted());
    }
  }
  std::vector<std::string> categories;
  for (int i = 0; i < count; ++i) {
    const float center = (horizontal ? top : left) + (i + 0.5f) * band;
    std::string label = std::to_string(i + 1);
    if (i < chart->xAxis.categories.count) label = value(chart->xAxis.categories.items[i]);
    else if (chart->xAxis.has_range)
      label = number(chart->xAxis.range_min + (chart->xAxis.range_max - chart->xAxis.range_min) * i /
                     (std::max)(1, count - 1));
    categories.push_back(label);
    view.center(label, horizontal ? left - 38 : center, horizontal ? center : bottom + 16,
                12, view.muted());
  }
  view.center(value(chart->xAxis.title), (left + right) / 2, bottom + 39, 12, view.muted());

  int bar_index = 0;
  std::size_t index = 0;
  for (auto *series = chart->series; series; series = series->next, ++index) {
    if (series->type != XY_SERIES_BAR) continue;
    const float bar_width = band * 0.65f / bar_series;
    for (int i = 0; i < series->data.count; ++i) {
      const float category = (horizontal ? top : left) + (i + 0.175f) * band + bar_width * bar_index;
      const float pos = coordinate(series->data.items[i]);
      const float start = (std::min)(pos, baseline);
      const float size = std::abs(pos - baseline);
      const std::string cat = i < static_cast<int>(categories.size()) ? categories[i] : std::to_string(i);
      if (horizontal) {
        view.rect(start, category, size, bar_width, view.series(index), Color::Transparent, 2);
        view.hit_box(cat, "bar-" + std::to_string(index), cat, start, category, size, bar_width, series->data.items[i]);
      } else {
        view.rect(category, start, bar_width, size, view.series(index), Color::Transparent, 2);
        view.hit_box(cat, "bar-" + std::to_string(index), cat, category, start, bar_width, size, series->data.items[i]);
      }
    }
    ++bar_index;
  }
  index = 0;
  for (auto *series = chart->series; series; series = series->next, ++index) {
    if (series->type != XY_SERIES_LINE) continue;
    const auto color = view.series(index);
    float prior_x = 0, prior_y = 0;
    for (int i = 0; i < series->data.count; ++i) {
      const float category = (horizontal ? top : left) + (i + 0.5f) * band;
      const float position = coordinate(series->data.items[i]);
      const float x = horizontal ? position : category;
      const float y = horizontal ? category : position;
      if (i > 0) view.line(prior_x, prior_y, x, y, color, 2.5f);
      view.commands.draw_circle(x, y, 3, Paint::solid(color), Paint::solid(view.card()), 1);
      const std::string cat = i < static_cast<int>(categories.size()) ? categories[i] : std::to_string(i);
      view.hit_box(cat, "line-" + std::to_string(index), cat, x - 8, y - 8, 16, 16, series->data.items[i]);
      prior_x = x;
      prior_y = y;
    }
  }
  return view.finish();
}

DiagramScene sankey(const Box *box, const Source &sample,
                    const charts::ui::ChartThemeTokens &theme) {
  const auto chart = parse_mermaid<sankey_parse, sankey_free_diagram>(sample);
  struct Node {
    std::string label;
    double input = 0, output = 0;
    std::size_t layer = 0, indegree = 0;
    std::vector<std::size_t> edges;
    float x = 0, y = 0, in_offset = 0, out_offset = 0;
  };
  struct Edge { std::size_t from, to; double weight; };
  std::vector<Node> nodes;
  std::vector<Edge> edges;
  std::unordered_map<std::string, std::size_t> ids;
  auto id = [&](const char *name) {
    const auto [entry, inserted] = ids.try_emplace(value(name), nodes.size());
    if (inserted) nodes.push_back(Node{entry->first});
    return entry->second;
  };
  for (auto *link = chart->links; link; link = link->next) {
    if (!std::isfinite(link->value) || link->value <= 0) continue;
    const auto from = id(link->source), to = id(link->target);
    nodes[from].output += link->value;
    nodes[to].input += link->value;
    nodes[to].indegree++;
    nodes[from].edges.push_back(edges.size());
    edges.push_back({from, to, link->value});
  }
  if (edges.empty()) throw std::runtime_error("Sankey has no positive flows");
  std::vector<std::size_t> ready;
  for (std::size_t i = 0; i < nodes.size(); ++i)
    if (nodes[i].indegree == 0) ready.push_back(i);
  std::size_t last_layer = 0;
  for (std::size_t i = 0; i < ready.size(); ++i) {
    const auto &source = nodes[ready[i]];
    for (const auto link : source.edges) {
      auto &target = nodes[edges[link].to];
      target.layer = (std::max)(target.layer, source.layer + 1);
      last_layer = (std::max)(last_layer, target.layer);
      if (--target.indegree == 0) ready.push_back(edges[link].to);
    }
  }
  if (ready.size() != nodes.size()) throw std::runtime_error("Sankey flow contains a cycle");

  constexpr float top = 42, gap = 20, node_width = 16, margin = 125;
  const auto volume = [](const Node &node) { return (std::max)(node.input, node.output); };
  std::vector<std::vector<std::size_t>> layers(last_layer + 1);
  for (std::size_t i = 0; i < nodes.size(); ++i)
    layers[nodes[i].edges.empty() ? last_layer : nodes[i].layer].push_back(i);
  std::size_t largest = 1;
  for (const auto &layer : layers) largest = (std::max)(largest, layer.size());
  Diagram view(box, theme, (std::max)(diagram_width, 2 * margin + 120.0f * last_layer),
               (std::max)(diagram_height, 2 * top + 60.0f * largest));
  double scale = std::numeric_limits<double>::infinity();
  for (const auto &layer : layers) {
    double total = 0;
    for (auto i : layer) total += volume(nodes[i]);
    if (total > 0) scale = (std::min)(scale, (view.height - 2 * top - gap * (layer.size() - 1)) / total);
  }
  for (std::size_t layer = 0; layer < layers.size(); ++layer) {
    float used = 0;
    for (auto i : layers[layer]) used += static_cast<float>(scale * volume(nodes[i])) + gap;
    float y = (view.height - used + gap) / 2;
    for (auto i : layers[layer]) {
      auto &node = nodes[i];
      node.x = margin + (view.width - 2 * margin) * layer / last_layer;
      node.y = y;
      y += static_cast<float>(scale * volume(node)) + gap;
    }
  }
  for (const auto &edge : edges) {
    auto &from = nodes[edge.from];
    auto &to = nodes[edge.to];
    const float thickness = static_cast<float>(scale * edge.weight);
    const float x1 = from.x + node_width, x2 = to.x;
    const float y1 = from.y + from.out_offset, y2 = to.y + to.in_offset;
    const float mid = (x1 + x2) / 2;
    from.out_offset += thickness;
    to.in_offset += thickness;
    char path[384];
    gUIkits::graphics::format_svg_path(path, sizeof(path),
        "M %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f V %.3f C %.3f %.3f %.3f %.3f %.3f %.3f Z",
        x1, y1, mid, y1, mid, y2, x2, y2, y2 + thickness,
        mid, y2 + thickness, mid, y1 + thickness, x1, y1 + thickness);
    auto color = view.series(edge.from);
    color.a = 0.34f;
    view.commands.fill_path(path, Paint::solid(color));
  }
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto &node = nodes[i];
    const float h = static_cast<float>(volume(node) * scale);
    view.rect(node.x, node.y, node_width, h, view.series(i), Color::Transparent, 2);
    const auto measured = view.measure(node.label, 13, true);
    const float x = node.x < view.width / 2 ? node.x - measured.width - 9 : node.x + node_width + 9;
    view.text(node.label, x, node.y + (h - measured.height) / 2, 13, view.ink(), true);
    view.hit_box(node.label, "sankey", node.label, node.x - 4, node.y, node_width + 8, h, volume(node));
  }
  return view.finish();
}

} // namespace

DiagramScene build_mermaid_chart_scene(const Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme) {
  switch (sample.kind) {
  case Kind::Quadrant: return quadrant(box, sample, theme);
  case Kind::Sankey: return sankey(box, sample, theme);
  case Kind::XYChart: return xychart(box, sample, theme);
  default: throw std::logic_error("Unknown Mermaid chart");
  }
}

} // namespace gChart::diagrams
