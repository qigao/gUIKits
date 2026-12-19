#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/widget.h>
#include <gChart/diagrams.h>
#include <gUIkits/box.h>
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

std::unique_ptr<gUIkits::Widget> create_markdown_chart(
    std::string_view source, float width, float height, const ResolveImage& resolve) {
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
    if (!option.contains("series") || (option["series"].is_array() && option["series"].empty())) {
        throw std::invalid_argument("Expected at least one ECharts series");
    }
    resolve_images(option, resolve);

    return create_guikits_chart_plot(option, width, height);
}

namespace {
using diagrams::Kind;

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
} // namespace

std::unique_ptr<gUIkits::Widget> create_markdown_diagram(
    const gUIkits::Element& host, std::string_view language, std::string_view source) {
    if (source.size() > 64 * 1024) throw std::length_error("Diagram source exceeds 64 KiB");
    if (source.find('\0') != std::string_view::npos) throw std::invalid_argument("Invalid diagram source");
    const auto kind = diagram_kind(language, source);
    constexpr float width = 740, height = 410;
    auto drawing = gUIkits::Box::record_preview(host, width, height, [&](gUIkits::Box& box) {
        const std::string input(source);
        auto* root = diagrams::create(box, {"markdown", "Diagram", kind, input}, width, height);
        root->add_class("md-diagram-root");
        box.load_native_styles(R"([{"targets":[[{"class":["md-diagram-root"]}]],
            "set":[["width","100%"],["height","100%"],["overflow","hidden"]]}])");
        return root;
    });
    for (const auto& command : drawing.commands()) {
        if (std::holds_alternative<gUIkits::DrawImageCommand>(command) ||
            std::holds_alternative<gUIkits::DrawSvgCommand>(command))
            throw std::invalid_argument("Diagram file references require an asset-enabled host");
    }
    gUIkits::NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [drawing = std::move(drawing)](const gUIkits::Element& slot,
                                                     gUIkits::RenderCommandList& commands) {
        const float scale = std::min(slot.width() / width, slot.height() / height);
        if (scale <= 0) return;
        const float x = (slot.width() - width * scale) / 2;
        const float y = (slot.height() - height * scale) / 2;
        commands.save();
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

}  // namespace gChart::api
