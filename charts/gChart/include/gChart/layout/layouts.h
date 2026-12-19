#pragma once

#include "gChart/coord/coordinate_system.h"
#include "gChart/data/graph.h"
#include "gChart/data/tree.h"
#include "gChart/model/global.h"
#include "gChart/zrender/types.h"

#include <unordered_map>
#include <vector>

namespace gChart::layout {

// Mirrors echarts/src/layout/barGrid.ts
struct BarColumnLayout {
    float width = 20.0f;
    float offset = 0.0f; // offset from band center
};
std::unordered_map<int, BarColumnLayout> computeBarGridLayout(
    const GlobalModel& ecModel,
    const Cartesian2D& cartesian);

// Mirrors echarts/src/chart/pie/pieLayout.ts
struct PieSliceLayout {
    int dataIndex = 0;
    float cx = 0.0f;
    float cy = 0.0f;
    float r0 = 0.0f;
    float r = 0.0f;
    float startAngle = 0.0f;
    float endAngle = 0.0f;
    float midAngle = 0.0f;
    double percent = 0.0;
};
std::vector<PieSliceLayout> computePieLayout(
    const SeriesModel& seriesModel,
    float viewWidth,
    float viewHeight,
    bool hasTitle,
    bool hasLegend);

// Squarified treemap layout
void computeTreemapLayout(TreeNode& root, const zr::BoundingRect& area, float gap = 2.0f);

// Radial sunburst layout
void computeSunburstLayout(TreeNode& root, float r0, float rMax);

// Funnel trapezoid layout
struct FunnelSliceLayout {
    int dataIndex = 0;
    zr::Vec2 topLeft, topRight, bottomRight, bottomLeft;
    zr::Vec2 center;
};
std::vector<FunnelSliceLayout> computeFunnelLayout(
    const SeriesModel& seriesModel,
    const zr::BoundingRect& area);

// Sankey layout (column assignment + iterative relaxation + ribbon offsets)
void computeSankeyLayout(GraphData& graph, const zr::BoundingRect& area,
                         float nodeWidth = 18.0f, float nodeGap = 10.0f);

// Graph layout ("circular" | "force" | "stress" | "none")
void computeGraphLayout(GraphData& graph, const std::string& layoutType,
                        const zr::BoundingRect& area);

// Tree layout ("orthogonal" with orient LR/RL/TB/BT, or "radial")
void computeTreeLayout(TreeNode& root,
                       const zr::BoundingRect& area,
                       const std::string& layoutMode = "orthogonal",
                       const std::string& orient = "LR");

// Chord layout (ECharts 6.1.0 — node arcs + ribbon sub-arcs)
void computeChordLayout(GraphData& graph,
                        float startAngleRad,
                        bool clockwise,
                        float padAngleRad,
                        float minAngleRad);

} // namespace gChart::layout
