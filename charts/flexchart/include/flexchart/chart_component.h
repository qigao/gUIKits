#pragma once

#include <flex/runtime/component.h>
#include <flex/runtime/group.h>
#include "flexchart/chart_ast.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace flex {
    class Instance; // Forward declaration

namespace chart {

struct ChartDatum {
    const Node* node;
    std::string id;
    std::string series;
    double value;
};

struct ChartPlotMetadata {
    std::vector<std::pair<std::string, Color>> series;
    std::vector<ChartDatum> data;
};

struct ChartComponentBuildOptions {
    bool show_title = true;
    bool show_legend = true;
    bool animate = true;
    Color accent{0.24f, 0.51f, 1.0f};
    Color axis_color{0.44f, 0.5f, 0.56f};
    Color title_color{0.12f, 0.14f, 0.17f};
    std::string font_family = "Arial";
    ChartPlotMetadata* metadata = nullptr;
};

/**
 * @brief Component that renders a chart based on the Chart DSL.
 */
class ChartComponent {
public:
    static void register_component();

    /**
     * @brief Builds a node tree from an AstChart.
     * 
     * @param chart The chart AST to render.
     * @param instance The flex instance (provides allocator and animation controller).
     * @return A Group node containing the chart representation.
     */
    static flex::Group* build(const std::shared_ptr<AstChart>& chart, flex::Instance& instance);
    static flex::Group* build(const std::shared_ptr<AstChart>& chart,
                              flex::Instance& instance,
                              const ChartComponentBuildOptions& options);
};

} // namespace chart
} // namespace flex
