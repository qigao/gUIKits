#include <iostream>
#include <string>
#include <stdexcept>
#include "flowchart_renderer.h"
#include "flowchart/flowchart_parser_wrapper.h"

extern "C" char* flowchart_to_json(FlowchartDiagram* diagram);
extern "C" void json_serialize_free(char* str);

int main() {
    const char* mermaid_code =
        "flowchart TD\n"
        "A[Start] -->|Yes| B{Is it working}\n";

    FlowchartDiagram* diagram = flowchart_parse(mermaid_code);
    if (!diagram) {
        std::cerr << "Parser failed!" << std::endl;
        return 1;
    }

    char* json = flowchart_to_json(diagram);
    if (!json) {
        flowchart_diagram_free(diagram);
        std::cerr << "JSON serialization failed!" << std::endl;
        return 1;
    }
    json_serialize_free(json);

    using namespace mermaid::flowchart;
    FlowchartRenderer renderer;
    LayoutSnapshot snapshot = renderer.layout(diagram);
    flowchart_diagram_free(diagram);

    if (snapshot.nodes.size() < 2 || snapshot.edges.empty())
        throw std::runtime_error("native layout must emit nodes and orthogonal edges");
    for (const auto& edge : snapshot.edges) {
        if (edge.points.size() < 2)
            throw std::runtime_error("native route has too few waypoints");
        for (std::size_t i = 1; i < edge.points.size(); ++i) {
            const auto& p = edge.points[i - 1];
            const auto& q = edge.points[i];
            if ((p.x == q.x) == (p.y == q.y))
                throw std::runtime_error("native route must have nonzero orthogonal segments");
        }
    }

    snapshot.total_width = 800;
    snapshot.total_height = 600;
    const std::string svg = FlowchartRenderer::to_svg(snapshot);
    if (svg.find("<svg") == std::string::npos || svg.find("Start") == std::string::npos ||
        svg.find("Is it working") == std::string::npos || svg.find("Yes") == std::string::npos ||
        svg.find("<rect") == std::string::npos || svg.find("<polygon") == std::string::npos ||
        svg.find("width=\"800\"") == std::string::npos ||
        svg.find("height=\"600\"") == std::string::npos ||
        svg.find("<path") == std::string::npos ||
        svg.find("</svg>") == std::string::npos) {
        std::cerr << svg << std::endl;
        throw std::runtime_error("generated flowchart SVG missing expected shapes or labels");
    }
    const auto empty = FlowchartRenderer::to_svg(LayoutSnapshot{});
    if (empty.find("<svg") == std::string::npos || empty.find("</svg>") == std::string::npos ||
        empty.find("width=\"200\"") == std::string::npos ||
        empty.find("height=\"200\"") == std::string::npos)
        throw std::runtime_error("empty flowchart must render with default dimensions");
    return 0;
}
