#pragma once

#include "flowchart/flowchart_ast.h"
#include "glayout/graph.h"
#include "glayout/orthogonal.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace mermaid::flowchart {

// Mermaid flowchart AST and direction adapter, independent of the renderer.
glayout::Layout place_flowchart_nodes(
    const FlowchartDiagram* diagram,
    const std::vector<FlowchartNode*>& nodes,
    const std::unordered_map<std::string, std::size_t>& index_of,
    const std::vector<double>& widths,
    const std::vector<double>& heights,
    double node_gap, double layer_gap);

// Renderer-neutral Mermaid routing adapter. No implicit solver fallback,
// bypass of obstacle constraints or silent unsupported-parameter behavior.
glayout::Routes route_flowchart_edges(
    const FlowchartDiagram* diagram,
    const std::unordered_map<std::string, std::size_t>& index_of,
    const glayout::Layout& placement);

} // namespace mermaid::flowchart
