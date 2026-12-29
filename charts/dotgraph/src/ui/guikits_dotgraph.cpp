#include "dotgraph/guikits_dotgraph.h"
#include "dotgraph/dotgraph_parser_wrapper.h"
#include "dotgraph_renderer.h"
#include "guikits_dotgraph_validation.h"

#include <charts/ui/scene_types.h>
#include <gUIkits/core/box.h>
#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace dotgraph {

GuiKitsDotGraphResult create_guikits_dotgraph(
    gUIkits::Box& box, std::string_view source,
    const GuiKitsDotGraphOptions& options) {
    try {
        detail::validate_options(options);
    } catch (const std::exception& error) {
        return {nullptr, error.what()};
    }
    if (source.size() > DOTGRAPH_MAX_INPUT_BYTES) {
        return {nullptr, "DOT input exceeds DOTGRAPH_MAX_INPUT_BYTES"};
    }
    if (source.find('\0') != std::string_view::npos) {
        return {nullptr, "DOT input contains embedded NUL byte"};
    }
    const std::string terminated_source(source);
    std::unique_ptr<DotGraphDiagram, decltype(&dotgraph_diagram_free)> diagram(
        dotgraph_parse(terminated_source.c_str()), &dotgraph_diagram_free);
    if (!diagram) {
        return {nullptr, dotgraph_get_last_error()};
    }

    diagram->routing_mode = options.routing_mode;
    if (options.routing_shape_buffer >= 0.0f)
        diagram->routing_shape_buffer = options.routing_shape_buffer;
    if (options.routing_nudging_distance >= 0.0f)
        diagram->routing_nudging_distance = options.routing_nudging_distance;
    if (options.routing_segment_penalty >= 0.0f)
        diagram->routing_segment_penalty = options.routing_segment_penalty;
    if (options.routing_angle_penalty >= 0.0f)
        diagram->routing_angle_penalty = options.routing_angle_penalty;
    if (options.routing_crossing_penalty >= 0.0f)
        diagram->routing_crossing_penalty = options.routing_crossing_penalty;
    if (options.routing_nudge_orthogonal_ends >= 0)
        diagram->routing_nudge_orthogonal_ends =
            options.routing_nudge_orthogonal_ends;
    if (options.routing_nudge_shared_paths >= 0)
        diagram->routing_nudge_shared_paths = options.routing_nudge_shared_paths;

    for (DotGraphNode* node = diagram->nodes; node; node = node->next) {
        const std::string label = dot_node_label(*node, diagram->node_defaults);
        const auto shape = dot_node_shape(*node, diagram->node_defaults);
        gUIkits::graphics::TextMetrics metrics{};
        const char separator = shape == DG_SHAPE_RECORD ? '|' : '\n';
        std::size_t start = 0;
        std::size_t end;
        do {
            end = label.find(separator, start);
            const auto part = label.substr(start, end - start);
            gUIkits::graphics::TextMetrics line{};
            if (!box.measure_text(part, options.font_family, options.font_size, false, line)) {
                float visual_cols = 0.0f;
                for (std::size_t bi = 0; bi < part.size();) {
                    const unsigned char ch = static_cast<unsigned char>(part[bi]);
                    if (ch < 0x80) { visual_cols += 1.0f; bi += 1; }
                    else if ((ch & 0xE0) == 0xC0) { visual_cols += 1.0f; bi += 2; }
                    else if ((ch & 0xF0) == 0xE0) { visual_cols += 1.85f; bi += 3; }
                    else { visual_cols += 1.85f; bi += 4; }
                }
                line = {visual_cols * options.font_size * 0.55f, options.font_size};
            }
            if (shape == DG_SHAPE_RECORD) {
                metrics.width = (std::max)(metrics.width, line.width);
                metrics.height = (std::max)(metrics.height, line.height);
            } else {
                metrics.width = (std::max)(metrics.width, line.width);
                metrics.height += line.height;
            }
            start = end + 1;
        } while (end != std::string::npos);
        float width = metrics.width + options.node_pad_x;
        float height = metrics.height + options.node_pad_y;
        switch (shape) {
        case DG_SHAPE_RECORD:
            width *= 1 + std::count(label.begin(), label.end(), '|');
            break;
        case DG_SHAPE_CIRCLE:
        case DG_SHAPE_DOUBLECIRCLE:
            width = height = (std::max)(width, height) + (shape == DG_SHAPE_DOUBLECIRCLE ? 10.0f : 0.0f);
            break;
        case DG_SHAPE_DIAMOND:
            width *= 1.55f;
            height *= 1.55f;
            break;
        case DG_SHAPE_TRIANGLE:
            width *= 1.65f;
            height *= 1.85f;
            break;
        case DG_SHAPE_CYLINDER:
            height *= 1.7f;
            break;
        case DG_SHAPE_PARALLELOGRAM:
            width *= 1.2f;
            break;
        case DG_SHAPE_COMPONENT:
            width *= 1.3f;
            break;
        default:
            break;
        }
        dotgraph_set_node_size(diagram.get(), node->id, width, height);
    }

    try {
        DotGraphRenderer renderer;
        LayoutSnapshot snapshot = renderer.layout(diagram.get());
        return {create_guikits_dotgraph(box, snapshot, options), {}};
    } catch (const std::exception& error) {
        return {nullptr, error.what()};
    }
}

} // namespace dotgraph
