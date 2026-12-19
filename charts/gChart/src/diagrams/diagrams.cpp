#include "diagram_preview.h"
#include <gUIkits/native_canvas_widget.h>
#include <algorithm>
#include <flowchart/flowchart_parser_wrapper.h>
#include <flowchart/guikits_flowchart.h>
#include <flowchart_renderer.h>
#include <flexinfographic.h>
#include <guikits_infographic.h>
#include <mindmap_layout.h>

extern "C" {
MindmapDiagram *mindmap_parse(const char *input);
void mindmap_free(MindmapDiagram *diagram);
}

namespace gChart::diagrams {
using namespace gUIkits;
namespace {
constexpr auto font = diagram_font;

struct CanvasFit {
  float scale, x, y;
};

CanvasFit fit(const Element &element, float width, float height) {
  const float scale = (std::min)(element.width() / width, element.height() / height);
  return {scale, (element.width() - width * scale) * 0.5f,
          (element.height() - height * scale) * 0.5f};
}

Element *flowchart(Box &box, const Source &sample) {
  FlowchartDiagram *parsed = nullptr;
  const auto status = flowchart_parse_ex(sample.source.c_str(), &parsed);
  const std::unique_ptr<FlowchartDiagram, decltype(&flowchart_diagram_free)>
      diagram(parsed, &flowchart_diagram_free);
  if (status != FLOWCHART_PARSE_COMPLETE || !diagram) {
    throw std::runtime_error(flowchart_get_last_error());
  }
  constexpr float text_size = 15.0f;
  for (auto *node = diagram->nodes; node; node = node->next) {
    gUIkits::graphics::TextMetrics metrics{};
    if (!box.measure_text(node->label ? node->label : node->id, font, text_size, false, metrics)) {
      throw std::runtime_error("Cannot measure flowchart labels");
    }
    flowchart_set_node_size(diagram.get(), node->id, metrics.width + 38, metrics.height + 22);
  }
  mermaid::flowchart::FlowchartRenderer renderer;
  auto layout = renderer.layout(diagram.get());
  layout.options.primary_color = "#e2edff";
  layout.options.background_color = "#ffffff";
  layout.options.line_color = "#435473";
  layout.options.text_color = "#142443";
  layout.options.font_family = font;
  layout.options.font_size = text_size;
  return mermaid::flowchart::create_guikits_flowchart(box, layout);
}

Element *mindmap(Box &box, const Source &sample) {
  const std::unique_ptr<MindmapDiagram, decltype(&mindmap_free)>
      diagram(mindmap_parse(sample.source.c_str()), &mindmap_free);
  if (!diagram) throw std::runtime_error("Cannot parse the Mermaid mind map");
  constexpr float text_size = 15.0f;
  std::vector<gUIkits::graphics::TextMetrics> label_metrics;
  mermaid::mindmap::Layout layout;
  const auto status = mermaid::mindmap::layout_mindmap(*diagram, [&](const MindmapNode &node) {
    gUIkits::graphics::TextMetrics metrics{};
    if (!box.measure_text(node.label, font, text_size, false, metrics)) {
      throw std::runtime_error("Cannot measure mind map labels");
    }
    label_metrics.push_back(metrics);
    return std::pair<double, double>{metrics.width + 28, metrics.height + 20};
  }, layout);
  if (!status) throw std::runtime_error(status.message);
  if (layout.geometry.nodes.empty()) throw std::runtime_error("Mind map has no nodes");
  std::vector<std::string> labels;
  for (const auto *node : layout.nodes) labels.emplace_back(node->label ? node->label : "");

  NativeCanvasWidget::Callbacks callbacks;
  callbacks.paint = [labels = std::move(labels), metrics = std::move(label_metrics),
                     graph = std::move(layout.geometry)](
                        const Element &element, RenderCommandList &commands) {
    const auto placement = fit(element, float(graph.width + 32), float(graph.height + 32));
    commands.save();
    commands.translate(placement.x, placement.y);
    commands.scale(placement.scale, placement.scale);
    commands.translate(16, 16);
    const auto edge = Paint::solid(Color::from_hex("#8093b8"));
    const auto fill = Paint::solid(Color::from_hex("#e3edff"));
    const auto root_fill = Paint::solid(Color::from_hex("#d3e2ff"));
    const auto text = Color::from_hex("#142443");
    for (const auto &node : graph.nodes) {
      if (node.parent == glayout::TreeNoParent) continue;
      const auto &parent = graph.nodes[node.parent];
      commands.draw_line(float(parent.x + parent.width * 0.5), float(parent.y + parent.height),
                         float(node.x + node.width * 0.5), float(node.y), edge, 1.5f);
    }
    for (std::size_t i = 0; i < labels.size(); ++i) {
      const auto &node = graph.nodes[i];
      commands.draw_rect(float(node.x), float(node.y), float(node.width), float(node.height),
                         8, node.parent == glayout::TreeNoParent ? root_fill : fill, edge, 1);
      commands.draw_text(labels[i], float(node.x + (node.width - metrics[i].width) / 2),
                         float(node.y + (node.height - metrics[i].height) / 2),
                         font, text_size, false, text);
    }
    commands.restore();
  };
  return box.create_widget<NativeCanvasWidget>("div", {}, std::move(callbacks));
}

} // namespace

Element *create(Box &box, const Source &sample, float plot_width, float plot_height) {
  switch (sample.kind) {
    case Kind::Mark:
      throw std::invalid_argument("Use the gChart plot API for JSON options");
    case Kind::Infographic: {
      flex::modules::infographic::FlexInfographic engine;
      auto parsed = engine.parse(sample.source);
      if (!parsed.success) throw std::runtime_error(parsed.get_error());
      const auto view = flex::modules::infographic::create_guikits_infographic(
          box, *parsed.infographic, {plot_width, plot_height, sample.id, sample.name, &flex::modules::infographic::build_gchart_delegated_scene});
      if (!view) throw std::runtime_error(view.error);
      return view.root;
    }
    case Kind::Flowchart:
      return flowchart(box, sample);
    case Kind::Mindmap:
      return mindmap(box, sample);
    case Kind::Block:
    case Kind::C4:
    case Kind::ClassDiagram:
    case Kind::ER:
    case Kind::StateDiagram:
      return mermaid_graph(box, sample);
    case Kind::Gantt:
    case Kind::Journey:
    case Kind::Kanban:
    case Kind::Sequence:
    case Kind::Timeline:
      return mermaid_story(box, sample);
    case Kind::Quadrant:
    case Kind::Sankey:
    case Kind::XYChart:
      return mermaid_chart(box, sample);
    case Kind::Dot:
      return dot_preview(box, sample.source, sample.polyline);
  }
  throw std::logic_error("Unknown diagram renderer");
}

} // namespace gChart::diagrams
