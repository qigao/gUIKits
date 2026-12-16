#pragma once

#include "gChart/coord/coordinate_system.h"
#include "gChart/model/global.h"
#include "gChart/zrender/storage.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gChart {

struct HoverInfo {
    int seriesIndex = -1;
    int dataIndex = -1;
    std::string id;
    std::string name;
    std::string seriesName;
    double value = 0.0;
    float pointerX = 0.0f;
    float pointerY = 0.0f;
};

using TooltipFormatterFn = std::function<std::string(const HoverInfo&)>;
using AxisLabelFormatterFn = std::function<std::string(
    std::string_view axisDim, int axisIndex, double value, std::string_view defaultLabel)>;

struct FormatterCallbacks {
    TooltipFormatterFn tooltip;
    AxisLabelFormatterFn axisLabel;
};

struct SelectionInfo {
    std::string id;
    std::string series;
};

struct LegendItemInfo {
    std::string name;
    zr::Color color;
    bool selected = true;
};

struct RenderContext {
    GlobalModel& ecModel;
    CoordinateSystemManager& coordMgr;
    zr::Storage& storage;
    float width = 800.0f;
    float height = 600.0f;
    float animProgress = 1.0f; // 0..1 entrance animation factor
    bool showTitle = true;
    bool showLegend = true;
    std::optional<HoverInfo> hovered;
    std::optional<SelectionInfo> selected;
    std::vector<LegendItemInfo> legendItems;
    const FormatterCallbacks* formatters = nullptr;
};

// Mirrors echarts/src/view/Component.ts
class ComponentView {
public:
    virtual ~ComponentView() = default;
    virtual void render(RenderContext& ctx) = 0;
};

// Mirrors echarts/src/view/Chart.ts
class ChartView {
public:
    virtual ~ChartView() = default;
    virtual void render(const SeriesModel& seriesModel, RenderContext& ctx) = 0;
};

} // namespace gChart
