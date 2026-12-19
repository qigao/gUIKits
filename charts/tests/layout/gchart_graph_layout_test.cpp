#include <gChart/layout/layouts.h>

#include <cmath>
#include <stdexcept>

using namespace gChart;

int main() {
    const zr::BoundingRect area{20, 40, 400, 240};
    GraphData graph;
    graph.nodes.resize(4);
    graph.edges = {{0, 1}, {1, 2}, {2, 3}};
    for (const auto* mode : {"force", "stress"}) {
        layout::computeGraphLayout(graph, mode, area);
        const auto first = graph.nodes;
        layout::computeGraphLayout(graph, mode, area);
        for (std::size_t i = 0; i < first.size(); ++i) {
            const auto& node = graph.nodes[i];
            if (!(node.x >= area.x && node.x <= area.right() &&
                  node.y >= area.y && node.y <= area.bottom()) ||
                node.x != first[i].x || node.y != first[i].y)
                throw std::runtime_error("Graph must be deterministic and inside the viewport");
        }
        if (std::hypot(first[0].x - first[3].x, first[0].y - first[3].y) <=
            std::hypot(first[0].x - first[1].x, first[0].y - first[1].y))
            throw std::runtime_error("Graph solver failed to unfold the chain");
    }

    TreeNode root;
    auto a = std::make_shared<TreeNode>(), b = std::make_shared<TreeNode>();
    root.children = {a, b};
    a->children.push_back(std::make_shared<TreeNode>());
    a->collapsed = true;
    layout::computeTreeLayout(root, area, "orthogonal", "RL");
    if (!(a->x < root.x && a->y < b->y && a->children[0]->depth == 0))
        throw std::runtime_error("Collapsed tree orientation or order changed");
    a->collapsed = false;
    layout::computeTreeLayout(root, area, "orthogonal", "BT");
    if (!(a->children[0]->y < a->y && a->y < root.y && a->x < b->x))
        throw std::runtime_error("Expanded tree lost its third level");
    layout::computeTreeLayout(root, area, "radial");
    if (root.x != area.cx() || root.y != area.cy() || (a->x == b->x && a->y == b->y))
        throw std::runtime_error("Radial tree seam overlaps");
}
