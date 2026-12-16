#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace gChart {

// Mirrors echarts/src/data/Graph.ts (for Graph & Sankey)
struct GraphNode {
    int index = 0;
    std::string id;
    std::string name;
    double value = 1.0;
    int category = 0;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float symbolSize = 18.0f;
    bool hasFixedPos = false;
    zr::Color color{0.31f, 0.44f, 0.87f, 1.0f};
    Option rawItem;
    int depth = 0; // Sankey column
    float startAngle = 0.0f; // Chord node arc start
    float endAngle = 0.0f;   // Chord node arc end
};

struct GraphEdge {
    int source = -1;
    int target = -1;
    double value = 1.0;
    float sy = 0.0f; // Sankey source y offset
    float ty = 0.0f; // Sankey target y offset
    float dy = 0.0f; // Sankey ribbon thickness
    float srcStartAngle = 0.0f, srcEndAngle = 0.0f; // Chord source sub-arc
    float dstStartAngle = 0.0f, dstEndAngle = 0.0f; // Chord target sub-arc
    Option rawItem;
};

struct GraphData {
    std::vector<GraphNode> nodes;
    std::vector<GraphEdge> edges;
    std::unordered_map<std::string, int> nameToIndex;

    int findNode(const Option& ref) const {
        if (ref.is_number_integer()) {
            const int i = ref.get<int>();
            return (i >= 0 && static_cast<std::size_t>(i) < nodes.size()) ? i : -1;
        }
        if (ref.is_string()) {
            auto it = nameToIndex.find(ref.get_ref<const std::string&>());
            return it != nameToIndex.end() ? it->second : -1;
        }
        return -1;
    }

    static GraphData fromOption(const Option& nodesOpt, const Option& linksOpt) {
        GraphData g;
        if (nodesOpt.is_array()) {
            for (const auto& item : nodesOpt) {
                if (!item.is_object()) continue;
                GraphNode n;
                n.index = static_cast<int>(g.nodes.size());
                n.rawItem = item;
                n.name = item.value("name", std::string{});
                n.id = item.contains("id") && item["id"].is_string()
                    ? item["id"].get<std::string>()
                    : (n.name.empty() ? ("n" + std::to_string(n.index)) : n.name);
                if (n.name.empty()) n.name = n.id;
                if (item.contains("value") && item["value"].is_number()) {
                    n.value = item["value"].get<double>();
                }
                if (item.contains("category") && item["category"].is_number_integer()) {
                    n.category = item["category"].get<int>();
                }
                if (item.contains("symbolSize") && item["symbolSize"].is_number()) {
                    n.symbolSize = item["symbolSize"].get<float>();
                }
                if (item.contains("x") && item["x"].is_number() &&
                    item.contains("y") && item["y"].is_number()) {
                    n.x = item["x"].get<float>();
                    n.y = item["y"].get<float>();
                    n.hasFixedPos = true;
                }
                g.nameToIndex[n.name] = n.index;
                g.nameToIndex[n.id] = n.index;
                g.nodes.push_back(std::move(n));
            }
        }
        if (linksOpt.is_array()) {
            for (const auto& link : linksOpt) {
                if (!link.is_object()) continue;
                if (!link.contains("source") || !link.contains("target")) continue;
                const int s = g.findNode(link["source"]);
                const int t = g.findNode(link["target"]);
                if (s < 0 || t < 0) continue;
                GraphEdge e;
                e.source = s;
                e.target = t;
                e.rawItem = link;
                if (link.contains("value") && link["value"].is_number()) {
                    e.value = link["value"].get<double>();
                }
                g.edges.push_back(std::move(e));
            }
        }
        return g;
    }
};

} // namespace gChart
