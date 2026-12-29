#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/core/widget.h>
#include "diagrams/diagram_preview.h"
#include <gUIkits/core/box.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>
#include <algorithm>

#include <cmath>
#include <stdexcept>

namespace gChart::api {

namespace {

void resolve_images(gChart::Option& node, const ResolveImage& resolve, bool image_field = false) {
    if (node.is_string()) {
        const auto& text = node.get_ref<const std::string&>();
        const bool symbol = text.rfind("image://", 0) == 0;
        if (!symbol && !image_field) return;
        const auto src = std::string_view(text).substr(symbol ? 8 : 0);
        auto path = resolve ? resolve(src) : std::string{};
        if (path.empty()) throw std::invalid_argument("Image symbols require an available local raster image");
        node = image_field ? path : "image://" + path;
    } else if (node.is_object()) {
        for (auto it = node.begin(); it != node.end(); ++it)
            resolve_images(it.value(), resolve, it.key() == "image");
    } else if (node.is_array()) {
        for (auto& item : node) resolve_images(item, resolve);
    }
}

} // namespace

std::unique_ptr<gUIkits::Widget> create_markdown_chart(std::string_view source, float width, float height) {
    return create_markdown_chart(source, width, height, {});
}

static Option markdown_option(std::string_view source, float width, float height,
                              const ResolveImage& resolve) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) {
        throw std::invalid_argument("Chart dimensions must be finite and positive");
    }
    if (source.size() > 64 * 1024) {
        throw std::length_error("Chart source exceeds 64 KiB");
    }
    if (source.find('\0') != std::string_view::npos) {
        throw std::invalid_argument("Invalid chart source");
    }

    gChart::Option option;
    std::string error;
    if (!gChart::parse_option(source, option, error)) {
        throw std::invalid_argument(error.empty() ? "Expected an ECharts JSON option object" : error);
    }
    if (!option.contains("series") || (!option["series"].is_object() &&
        (!option["series"].is_array() || option["series"].empty()))) {
        throw std::invalid_argument("Expected at least one ECharts series");
    }
    if (option["series"].is_array())
        for (const auto& item : option["series"])
            if (!item.is_object()) throw std::invalid_argument("Expected a series object");
    resolve_images(option, resolve);
    return option;
}

std::unique_ptr<gUIkits::Widget> create_markdown_chart(
    std::string_view source, float width, float height, const ResolveImage& resolve) {
    return create_guikits_chart_plot(markdown_option(source, width, height, resolve), width, height);
}

PlotUpdate update_markdown_chart(std::unique_ptr<gUIkits::Widget>& plot,
    std::string_view source, float width, float height, const ResolveImage& resolve) {
    auto option = markdown_option(source, width, height, resolve);
    auto enable_transition = [](Option& series) {
        if (!series.contains("universalTransition")) series["universalTransition"] = true;
    };
    if (option["series"].is_object()) enable_transition(option["series"]);
    else for (auto& series : option["series"]) enable_transition(series);
    return update_guikits_chart_plot(plot, option, width, height);
}

namespace {
using diagrams::Kind;
constexpr float max_diagram_scale = 1.6f;

Kind diagram_kind(std::string_view language, std::string_view& source) {
    if (language == "dot" || language == "graphviz" || language == "dotgraph") return Kind::Dot;
    if (language == "infographic") return Kind::Infographic;
    if (language != "mermaid") throw std::invalid_argument("Unknown diagram language");
    while (!source.empty()) {
        source.remove_prefix(std::min(source.size(), source.find_first_not_of(" \t\r\n")));
        if (source.substr(0, 2) != "%%") break;
        source.remove_prefix(std::min(source.size(), source.find('\n')));
    }
    const auto header = source.substr(0, source.find_first_of(" \t\r\n;"));
    static constexpr std::pair<std::string_view, Kind> types[] = {
        {"graph", Kind::Flowchart}, {"flowchart", Kind::Flowchart}, {"mindmap", Kind::Mindmap},
        {"block-beta", Kind::Block}, {"block", Kind::Block}, {"classDiagram", Kind::ClassDiagram},
        {"erDiagram", Kind::ER}, {"gantt", Kind::Gantt}, {"journey", Kind::Journey},
        {"kanban", Kind::Kanban}, {"quadrantChart", Kind::Quadrant}, {"sankey-beta", Kind::Sankey},
        {"sankey", Kind::Sankey}, {"sequenceDiagram", Kind::Sequence}, {"stateDiagram", Kind::StateDiagram},
        {"stateDiagram-v2", Kind::StateDiagram}, {"timeline", Kind::Timeline},
        {"xychart-beta", Kind::XYChart}, {"xychart", Kind::XYChart}
    };
    if (header.substr(0, 2) == "C4") return Kind::C4;
    for (const auto& [name, kind] : types)
        if (header == name) return kind;
    throw std::invalid_argument("Missing or unsupported Mermaid diagram type");
}

diagrams::DiagramScene record_diagram(const gUIkits::Element& host, Kind kind, std::string_view source) {
    // Keep the native scene bounds. Rendering an interactive widget into a fixed
    // canvas first would double-fit the diagram and record the start of its fade.
    if (kind != Kind::Infographic)
        return diagrams::build_diagram_scene(host.owner_box_, kind, source, charts::ui::resolve_chart_theme(host), false);

    // Infographics are widget trees and require a layout pass.
    diagrams::DiagramScene scene;
    scene.commands = gUIkits::Box::record_preview(host, scene.width, scene.height, [&](gUIkits::Box& box) {
        // This recording has no animation clock. Capture the final reveal state.
        gUIkits::motion::set_reduced_motion(box, true);
        const std::string input(source);
        auto* root = diagrams::create(box, {"markdown", "Diagram", kind, input}, scene.width, scene.height);
        root->add_class("md-diagram-root");
        box.load_style_layer(([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({cls("md-diagram-root")}).set({
              {"width", "100%"},
              {"height", "100%"},
              {"overflow", "hidden"},
              {"border-color", "#e2e8f0"},
          });
          // The static chart already paints its own labels and legend.
          layer.rule({attr("data-slot", "chart-legend")}).apply("hidden");
          // Reserve the title's height before fitting the plot to the remaining space.
          for (auto slot : {"chart-surface", "infographic-surface"})
              layer.rule({attr("data-slot", slot)}).apply("flex-1 min-h-0");
          for (auto slot : {"chart-plot", "infographic-plot"})
              layer.rule({attr("data-slot", slot)}).apply("h-full min-h-0");
          return layer;
        }()));
        return root;
    });
    return scene;
}
} // namespace

std::unique_ptr<gUIkits::Widget> create_markdown_diagram(
    const gUIkits::Element& host, std::string_view language, std::string_view source) {
    if (source.size() > 64 * 1024) throw std::length_error("Diagram source exceeds 64 KiB");
    if (source.find('\0') != std::string_view::npos) throw std::invalid_argument("Invalid diagram source");
    const auto kind = diagram_kind(language, source);
    auto scene = record_diagram(host, kind, source);
    for (const auto& command : scene.commands.commands()) {
        if (std::holds_alternative<gUIkits::DrawImageCommand>(command) ||
            std::holds_alternative<gUIkits::DrawSvgCommand>(command))
            throw std::invalid_argument("Diagram file references require an asset-enabled host");
    }
    gUIkits::NativeCanvasWidget::Callbacks callbacks;
    // Measure the same recording that will be painted. The embedding view
    // controls the height limits and may also assign a fixed-size slot.
    callbacks.measure = [width = scene.width, height = scene.height](
        const gUIkits::Element&, float available_width, float, float& w, float& h) {
        if (width <= 0 || height <= 0) return false;
        const float scale = available_width > 0 ? std::min(available_width / width, max_diagram_scale) : 1.f;
        w = width * scale;
        h = height * scale;
        return true;
    };
    callbacks.paint = [drawing = std::move(scene.commands), width = scene.width, height = scene.height](
        const gUIkits::Element& slot, gUIkits::RenderCommandList& commands) {
        if (width <= 0 || height <= 0 || slot.width() <= 0 || slot.height() <= 0) return;
        const float scale = std::min({slot.width() / width, slot.height() / height, max_diagram_scale});
        const float x = (slot.width() - width * scale) / 2;
        const float y = (slot.height() - height * scale) / 2;
        commands.save();
        commands.clip_rect(0, 0, slot.width(), slot.height());
        commands.translate(x, y);
        commands.scale(scale, scale);
        commands.push_transform_prefix(gUIkits::graphics::make_translation(x, y) *
                                       gUIkits::graphics::make_scale(scale, scale));
        commands.append_with_transform_prefix(drawing.commands());
        commands.pop_transform_prefix();
        commands.restore();
    };
    return std::make_unique<gUIkits::NativeCanvasWidget>(std::move(callbacks));
}

std::unique_ptr<gUIkits::Widget> preview_markdown_diagram(
    const gUIkits::Element& host, std::string_view language, std::string_view lines) {
    if (lines.empty() || lines.back() != '\n' || lines.size() > 64 * 1024) return {};
    const auto header = lines.find('\n', lines.find_first_not_of(" \t\r\n"));
    if (header == lines.npos || lines.find_first_not_of(" \t\r\n", header + 1) == lines.npos) return {};
    try {
        // The DOT parser expects the outer graph to close. Only the temporary
        // display copy can supply this delimiter. Nested syntax stays strict.
        if ((language == "dot" || language == "graphviz" || language == "dotgraph") &&
            lines[lines.find_last_not_of(" \t\r\n")] != '}')
            return create_markdown_diagram(host, language, std::string(lines) + "}");
        return create_markdown_diagram(host, language, lines);
    } catch (const std::exception&) {
        // A complete line can still be inside a multiline construct.
        return {};
    }
}

}  // namespace gChart::api
