#include "catalog.h"

#include <unordered_map>

namespace chart_gallery {
namespace {

const char *resolve_category(const Sample &s) {
  if (s.family == Family::DotGraph) return "dot-graphs";
  if (s.family == Family::Mermaid) {
    switch (s.kind) {
      case Kind::Sequence:
      case Kind::Gantt:
      case Kind::Journey:
      case Kind::Kanban:
      case Kind::Timeline:
        return "mermaid-planning";
      case Kind::Quadrant:
      case Kind::Sankey:
      case Kind::XYChart:
        return "mermaid-charts";
      default:
        return "mermaid-diagrams";
    }
  }
  if (s.family == Family::Infographic) {
    const std::string_view id = s.id;
    if (id == "timeline" || id == "roadmap" || id == "process" || id == "zigzag" || id == "circular") {
      return "info-sequence";
    }
    if (id == "swot" || id == "tree") return "info-structure";
    return "info-charts";
  }
  static const std::unordered_map<std::string_view, const char *> kGChartCategories{
      // Basic & Trend
      {"bar", "basic"},
      {"line", "basic"},
      {"area", "basic"},
      {"point", "basic"},
      {"pie", "basic"},
      {"arc", "basic"},
      {"half-donut-echart", "basic"},
      {"step-area-echart", "basic"},
      {"bar-race-echart", "basic"},
      // Stock & Finance
      {"candlestick", "stock"},
      {"candlestick-markers-echart", "stock"},
      {"stock-kline-volume-echart", "stock"},
      {"stock-macd-bollinger-echart", "stock"},
      {"stock-intraday-echart", "stock"},
      {"stock-ohlc-echart", "stock"},
      {"candlestick-horizontal-echart", "stock"},
      // Maps & Geo
      {"geoshape", "maps"},
      {"china-map-echart", "maps"},
      {"map3d-echart", "maps"},
      {"globe3d-echart", "maps"},
      {"lines-echart", "maps"},
      // Stats & Heatmap
      {"boxplot", "statistical"},
      {"radar", "statistical"},
      {"rect", "statistical"},
      {"calendar-echart", "statistical"},
      {"matrix-echart", "statistical"},
      {"errorbar", "statistical"},
      {"errorband", "statistical"},
      {"parallel-echart", "statistical"},
      // Hierarchy & Flow
      {"treemap", "hierarchy"},
      {"sunburst", "hierarchy"},
      {"tree-echart", "hierarchy"},
      {"sankey-echart", "hierarchy"},
      {"chord-echart", "hierarchy"},
      {"funnel-echart", "hierarchy"},
      {"themeriver-echart", "hierarchy"},
      // Gauges & Marks
      {"gauge", "indicators"},
      {"pictorial-echart", "indicators"},
      {"axisbreak-echart", "indicators"},
      {"trail", "indicators"},
      {"rule", "indicators"},
      {"tick", "indicators"},
      {"text", "indicators"},
      {"image", "indicators"},
      // 3D Bars & Voxel
      {"bar3d-echart", "3d-bars"},
      {"bar3d-stack-echart", "3d-bars"},
      {"bar3d-cylinders-echart", "3d-bars"},
      {"bar3d-markers-echart", "3d-bars"},
      {"ortho-bevel3d-echart", "3d-bars"},
      {"voxel3d-echart", "3d-bars"},
      // 3D Scatter & Lines
      {"scatter3d-echart", "3d-scatter"},
      {"scatter3d-markarea-echart", "3d-scatter"},
      {"dataset3d-echart", "3d-scatter"},
      {"line3d-echart", "3d-scatter"},
      {"line3d-ribbon-echart", "3d-scatter"},
      {"graph3d-echart", "3d-scatter"},
      // 3D Surface & City
      {"surface3d-echart", "3d-surfaces"},
      {"torus3d-echart", "3d-surfaces"},
      {"surface-projection3d-echart", "3d-surfaces"},
      {"pie3d-echart", "3d-surfaces"},
      {"flowgl-echart", "3d-surfaces"},
      {"polygons3d-echart", "3d-surfaces"},
  };
  if (const auto it = kGChartCategories.find(s.id); it != kGChartCategories.end()) {
    return it->second;
  }
  return "basic";
}

Sample echart(const char *id, const char *name, const char *json_spec) {
  return {id, name, Family::gChart, Kind::Mark, std::string(json_spec)};
}

Sample infographic(const char *id, const char *name, const char *layout, const char *items) {
  return {id, name, Family::Infographic, Kind::Infographic,
          std::string("infographic ") + layout + "\ndata\n  items\n" + items +
              "\ntheme\n  palette #3b60da #1b9c86 #f2a346 #9662cf\n"};
}

constexpr auto project_steps = R"(    - label Discover
      desc Interview the team
      time Week 1
    - label Design
      desc Prototype the flow
      time Week 2
    - label Build
      desc Implement the release
      time Week 4
    - label Launch
      desc Review adoption
      time Week 6)";
constexpr auto mix = R"(    - label Direct
      value 45
    - label Partners
      value 28
    - label Retail
      value 17
    - label Online
      value 10)";

} // namespace

const std::vector<Sample> &samples() {
  static const std::vector<Sample> catalog = [] {
    std::vector<Sample> list{
      echart("bar", "Bar chart", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{ "type": "bar", "data": [28, 43, 35, 62, 54, 76] }]
})json"),
      echart("line", "Line chart", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{ "type": "line", "data": [28, 43, 35, 62, 54, 76] }]
})json"),
      echart("area", "Area chart", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{ "type": "line", "smooth": true, "areaStyle": { "opacity": 0.3 }, "data": [28, 43, 35, 62, 54, 76] }]
})json"),
      echart("point", "Scatter plot", R"json({
  "legend": { "show": true },
  "xAxis": { "type": "value" },
  "yAxis": { "type": "value" },
  "series": [
    { "name": "Station A", "type": "scatter", "data": [[12, 30], [15, 44], [18, 35], [21, 53], [25, 70], [31, 74]] },
    { "name": "Station B", "type": "scatter", "data": [[14, 28], [17, 34], [21, 46], [24, 51], [27, 57], [29, 66]] }
  ]
})json"),
      echart("pie", "Pie chart", R"json({
  "legend": { "show": true },
  "series": [{
    "type": "pie",
    "radius": "68%",
    "data": [
      { "name": "Direct", "value": 45 },
      { "name": "Partners", "value": 28 },
      { "name": "Retail", "value": 17 },
      { "name": "Online", "value": 10 }
    ]
  }]
})json"),
      echart("arc", "Donut chart", R"json({
  "legend": { "show": true },
  "series": [{
    "type": "pie",
    "radius": ["45%", "72%"],
    "label": { "show": false },
    "data": [
      { "name": "Direct", "value": 45 },
      { "name": "Partners", "value": 28 },
      { "name": "Retail", "value": 17 },
      { "name": "Online", "value": 10 }
    ]
  }]
})json"),
      echart("radar", "Radar chart", R"json({
  "radar": {
    "indicator": [
      { "name": "Latency", "max": 100 },
      { "name": "Coverage", "max": 100 },
      { "name": "Recovery", "max": 100 },
      { "name": "Capacity", "max": 100 },
      { "name": "Stability", "max": 100 }
    ]
  },
  "series": [{
    "type": "radar",
    "areaStyle": { "opacity": 0.25 },
    "data": [{ "name": "Score", "value": [85, 70, 92, 64, 79] }]
  }]
})json"),
      echart("boxplot", "Box plot", R"json({
  "xAxis": { "type": "category", "data": ["A", "B", "C"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "boxplot",
    "data": [
      [10, 22, 32, 46, 59],
      [18, 26, 45, 54, 72],
      [31, 40, 53, 65, 91]
    ]
  }]
})json"),
      echart("candlestick", "Candlestick chart", R"json({
  "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu", "Fri"] },
  "yAxis": { "type": "value", "scale": true },
  "series": [{
    "type": "candlestick",
    "data": [
      [20, 34, 15, 38],
      [34, 29, 25, 42],
      [29, 44, 27, 48],
      [44, 38, 33, 50],
      [38, 52, 36, 56]
    ]
  }]
})json"),
      echart("funnel-echart", "Funnel chart", R"json({
  "legend": { "show": true },
  "series": [{
    "type": "funnel",
    "data": [
      { "name": "Visits", "value": 100 },
      { "name": "Signups", "value": 64 },
      { "name": "Trials", "value": 38 },
      { "name": "Paid", "value": 20 }
    ]
  }]
})json"),
      echart("gauge", "Gauge chart", R"json({
  "series": [{
    "type": "gauge",
    "progress": { "show": true },
    "detail": { "formatter": "{c}%" },
    "data": [{ "name": "CPU Load", "value": 72 }]
  }]
})json"),
      echart("treemap", "Treemap chart", R"json({
  "series": [{
    "type": "treemap",
    "data": [
      { "name": "Compute", "value": 42, "children": [
        { "name": "GPU", "value": 26 },
        { "name": "CPU", "value": 16 }
      ]},
      { "name": "Storage", "value": 28 },
      { "name": "Network", "value": 19 }
    ]
  }]
})json"),
      echart("sunburst", "Sunburst chart", R"json({
  "series": [{
    "type": "sunburst",
    "radius": ["15%", "84%"],
    "data": [
      { "name": "Core", "children": [
        { "name": "Layout", "value": 18 },
        { "name": "Render", "value": 24 }
      ]},
      { "name": "Charts", "children": [
        { "name": "Cartesian", "value": 20 },
        { "name": "Radial", "value": 14 }
      ]}
    ]
  }]
})json"),
      echart("sankey-echart", "Sankey flow", R"json({
  "series": [{
    "type": "sankey",
    "data": [
      { "name": "Organic" }, { "name": "Paid" }, { "name": "Landing" }, { "name": "Checkout" }, { "name": "Retained" }
    ],
    "links": [
      { "source": "Organic", "target": "Landing", "value": 40 },
      { "source": "Paid", "target": "Landing", "value": 25 },
      { "source": "Landing", "target": "Checkout", "value": 45 },
      { "source": "Checkout", "target": "Retained", "value": 32 }
    ]
  }]
})json"),
      echart("errorbar", "Error bars", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "custom",
    "renderShape": "errorbar",
    "data": [
      [0, 28, 24, 32],
      [1, 43, 37, 49],
      [2, 35, 30, 40],
      [3, 62, 54, 70],
      [4, 54, 48, 60],
      [5, 76, 73, 79]
    ]
  }]
})json"),
      echart("errorband", "Error band", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "custom",
    "renderShape": "errorband",
    "data": [
      [0, 28, 24, 32],
      [1, 43, 37, 49],
      [2, 35, 30, 40],
      [3, 62, 54, 70],
      [4, 54, 48, 60],
      [5, 76, 73, 79]
    ]
  }]
})json"),
      echart("trail", "Variable-width trail", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "custom",
    "renderShape": "trail",
    "data": [
      [0, 28, 3],
      [1, 43, 6],
      [2, 35, 8],
      [3, 62, 5],
      [4, 54, 11],
      [5, 76, 15]
    ]
  }]
})json"),
      echart("rect", "Heatmap", R"json({
  "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed"] },
  "yAxis": { "type": "category", "data": ["09:00", "12:00", "15:00"] },
  "visualMap": { "min": 15, "max": 95, "show": false },
  "series": [{
    "type": "heatmap",
    "data": [
      [0, 0, 32], [1, 0, 68], [2, 0, 83],
      [0, 1, 76], [1, 1, 45], [2, 1, 22],
      [0, 2, 21], [1, 2, 55], [2, 2, 91]
    ]
  }]
})json"),
      echart("rule", "Reference lines", R"json({
  "xAxis": { "type": "category", "data": ["Direct", "Partners", "Retail", "Online"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "custom",
    "renderShape": "rule",
    "data": [
      { "name": "Direct", "value": [0, 45] },
      { "name": "Partners", "value": [1, 28] },
      { "name": "Retail", "value": [2, 17] },
      { "name": "Online", "value": [3, 10] }
    ]
  }]
})json"),
      echart("tick", "Tick marks", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr", "May", "Jun"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "custom",
    "renderShape": "tick",
    "data": [28, 43, 35, 62, 54, 76]
  }]
})json"),
      echart("text", "Text annotations", R"json({
  "xAxis": { "type": "category", "data": ["Jan", "Mar", "May"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "scatter",
    "symbolSize": 10,
    "label": { "show": true },
    "data": [
      { "name": "Jan", "value": [0, 28], "labelText": "Baseline" },
      { "name": "Mar", "value": [1, 42], "labelText": "Pilot" },
      { "name": "May", "value": [2, 62], "labelText": "Release" }
    ]
  }]
})json"),
      echart("geoshape", "World Choropleth Map (real GeoJSON)", R"json({
  "title": { "text": "Global Cloud Adoption (World Map)" },
  "visualMap": { "min": 10, "max": 100, "left": 10, "bottom": 10, "inRange": { "color": ["#dbeafe", "#60a5fa", "#2563eb", "#1e3a8a"] } },
  "series": [{
    "name": "Adoption",
    "type": "map",
    "map": "world",
    "roam": true,
    "itemStyle": { "areaColor": "#e2e8f0", "borderColor": "#ffffff", "borderWidth": 0.6 },
    "emphasis": { "itemStyle": { "areaColor": "#f59e0b" } },
    "data": [
      { "name": "United States", "value": 95 },
      { "name": "China", "value": 92 },
      { "name": "Germany", "value": 84 },
      { "name": "United Kingdom", "value": 86 },
      { "name": "Japan", "value": 88 },
      { "name": "France", "value": 78 },
      { "name": "Canada", "value": 82 },
      { "name": "Australia", "value": 79 },
      { "name": "Brazil", "value": 64 },
      { "name": "India", "value": 74 },
      { "name": "Russia", "value": 52 },
      { "name": "South Africa", "value": 46 }
    ]
  }]
})json"),
      echart("china-map-echart", "China Provincial Map (real GeoJSON)", R"json({
  "title": { "text": "China Regional Activity (34 Provinces)" },
  "visualMap": { "min": 10, "max": 100, "left": 10, "bottom": 10, "inRange": { "color": ["#ecfdf5", "#6ee7b7", "#10b981", "#047857"] } },
  "series": [{
    "name": "Index",
    "type": "map",
    "map": "china",
    "roam": true,
    "itemStyle": { "areaColor": "#f1f5f9", "borderColor": "#94a3b8", "borderWidth": 0.7 },
    "emphasis": { "itemStyle": { "areaColor": "#f59e0b" } },
    "data": [
      { "name": "北京", "value": 98 },
      { "name": "上海", "value": 96 },
      { "name": "广东", "value": 94 },
      { "name": "浙江", "value": 89 },
      { "name": "江苏", "value": 87 },
      { "name": "四川", "value": 78 },
      { "name": "湖北", "value": 74 },
      { "name": "山东", "value": 81 },
      { "name": "福建", "value": 76 },
      { "name": "陕西", "value": 68 },
      { "name": "新疆", "value": 45 },
      { "name": "西藏", "value": 32 },
      { "name": "黑龙江", "value": 54 },
      { "name": "台湾", "value": 82 }
    ]
  }]
})json"),
      echart("image", "Image markers", R"json({
  "xAxis": { "type": "category", "data": ["Profile A", "Profile B"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "scatter",
    "symbolSize": [62, 62],
    "data": [
      { "name": "Profile A", "value": [0, 34], "image": "local-preview.jpg" },
      { "name": "Profile B", "value": [1, 62], "image": "remote-preview.jpg" }
    ]
  }]
})json"),
      echart("chord-echart", "Chord flow (ECharts 6)", R"json({
  "title": { "text": "Service Traffic Chord" },
  "legend": { "show": true },
  "series": [{
    "type": "chord",
    "padAngle": 4,
    "lineStyle": { "color": "gradient", "opacity": 0.5 },
    "data": [{ "name": "Gateway" }, { "name": "Auth" }, { "name": "Billing" }, { "name": "Search" }],
    "links": [
      { "source": "Gateway", "target": "Auth", "value": 34 },
      { "source": "Gateway", "target": "Search", "value": 48 },
      { "source": "Auth", "target": "Billing", "value": 22 },
      { "source": "Search", "target": "Billing", "value": 18 },
      { "source": "Billing", "target": "Gateway", "value": 14 }
    ]
  }]
})json"),
      echart("matrix-echart", "Matrix heatmap (ECharts 6)", R"json({
  "title": { "text": "Regional Matrix (ECharts 6)" },
  "matrix": {
    "x": { "data": [{ "value": "Americas", "children": ["US", "CA"] }, { "value": "EMEA", "children": ["UK", "DE"] }] },
    "y": { "data": [{ "value": "Cloud", "children": ["Compute", "Storage"] }, "AI"] }
  },
  "series": [{
    "type": "heatmap",
    "coordinateSystem": "matrix",
    "label": { "show": true },
    "data": [
      ["US", "Compute", 92], ["CA", "Compute", 64], ["UK", "Compute", 78], ["DE", "Compute", 81],
      ["US", "Storage", 75], ["CA", "Storage", 52], ["UK", "Storage", 68], ["DE", "Storage", 70],
      ["US", "AI", 98], ["CA", "AI", 60], ["UK", "AI", 84], ["DE", "AI", 88]
    ]
  }]
})json"),
      echart("calendar-echart", "Calendar heatmap", R"json({
  "title": { "text": "Q1 Commit Activity" },
  "visualMap": { "min": 0, "max": 100, "orient": "horizontal", "left": "center", "bottom": 6 },
  "calendar": { "range": ["2025-01-01", "2025-03-31"], "cellSize": [18, 18] },
  "series": [{
    "type": "heatmap",
    "coordinateSystem": "calendar",
    "data": [
      ["2025-01-06", 28], ["2025-01-15", 72], ["2025-01-24", 44],
      ["2025-02-03", 91], ["2025-02-14", 65], ["2025-02-26", 83],
      ["2025-03-05", 50], ["2025-03-18", 96], ["2025-03-27", 77]
    ]
  }]
})json"),
      echart("tree-echart", "Organization tree (ECharts)", R"json({
  "title": { "text": "Platform Architecture Tree" },
  "series": [{
    "type": "tree",
    "orient": "LR",
    "symbolSize": 9,
    "data": [{
      "name": "NanoGUI",
      "children": [
        { "name": "gUIkits", "children": [{ "name": "Layout" }, { "name": "Style" }, { "name": "Widgets" }] },
        { "name": "gChart", "children": [{ "name": "ZRender" }, { "name": "Coords" }, { "name": "Charts" }] },
        { "name": "gCanvas" }
      ]
    }]
  }]
})json"),
      echart("parallel-echart", "Parallel coordinates", R"json({
  "title": { "text": "Model Benchmarks" },
  "parallelAxis": [
    { "dim": 0, "name": "Latency (ms)" },
    { "dim": 1, "name": "Throughput" },
    { "dim": 2, "name": "Accuracy" },
    { "dim": 3, "name": "Tier", "type": "category", "data": ["Lite", "Std", "Pro"] }
  ],
  "series": [{
    "type": "parallel",
    "smooth": true,
    "data": [
      [18, 420, 86, "Lite"],
      [32, 310, 92, "Std"],
      [48, 220, 97, "Pro"]
    ]
  }]
})json"),
      echart("themeriver-echart", "ThemeRiver stream", R"json({
  "title": { "text": "Topic Stream" },
  "legend": { "show": true },
  "singleAxis": { "type": "value" },
  "series": [{
    "type": "themeRiver",
    "data": [
      [1, 14, "Web"], [2, 22, "Web"], [3, 18, "Web"], [4, 26, "Web"],
      [1, 10, "Mobile"], [2, 16, "Mobile"], [3, 28, "Mobile"], [4, 24, "Mobile"],
      [1, 8, "Desktop"], [2, 12, "Desktop"], [3, 15, "Desktop"], [4, 20, "Desktop"]
    ]
  }]
})json"),
      echart("pictorial-echart", "Pictorial bar", R"json({
  "title": { "text": "Fleet Capacity" },
  "xAxis": { "type": "category", "data": ["West", "Central", "East", "North"] },
  "yAxis": { "type": "value" },
  "series": [{
    "type": "pictorialBar",
    "symbol": "path://M 0 10 L 5 0 L 10 10 Z",
    "symbolRepeat": true,
    "symbolClip": true,
    "symbolSize": [18, 12],
    "data": [42, 78, 64, 92]
  }]
})json"),
      echart("lines-echart", "Curved flow lines", R"json({
  "title": { "text": "Network Routes" },
  "xAxis": { "type": "value", "min": 0, "max": 100 },
  "yAxis": { "type": "value", "min": 0, "max": 100 },
  "series": [{
    "type": "lines",
    "coordinateSystem": "cartesian2d",
    "effect": { "show": true, "symbol": "arrow", "symbolSize": 7 },
    "lineStyle": { "curveness": 0.25, "width": 2.2 },
    "data": [
      { "name": "US->EU", "coords": [[12, 65], [78, 72]] },
      { "name": "EU->AP", "coords": [[78, 72], [88, 28]] },
      { "name": "US->AP", "coords": [[12, 65], [88, 28]] }
    ]
  }]
})json"),
      echart("axisbreak-echart", "Axis break + Decal (ECharts 6)", R"json({
  "aria": { "enabled": true, "decal": { "show": true } },
  "title": { "text": "Outlier Comparison (Axis Break)" },
  "toolbox": { "show": true, "feature": { "magicType": { "type": ["line", "bar"] }, "restore": { "show": true } } },
  "xAxis": { "type": "category", "data": ["Base", "Mid", "Target", "Outlier"] },
  "yAxis": { "type": "value", "breaks": [{ "start": 120, "end": 900, "gap": "8%" }] },
  "series": [{
    "name": "Requests",
    "type": "bar",
    "label": { "show": true },
    "data": [45, 72, 95, 1080]
  }]
})json"),
      echart("bar-race-echart", "Bar race (realtimeSort)", R"json({
  "title": { "text": "Runtime Throughput Ranking" },
  "xAxis": { "type": "value", "axisLine": { "show": true, "symbol": ["none", "arrow"] } },
  "yAxis": { "type": "category", "inverse": true, "data": ["Ruby", "Python", "Go", "Rust", "C++"] },
  "series": [{
    "name": "Ops/sec",
    "type": "bar",
    "realtimeSort": true,
    "colorBy": "data",
    "label": { "show": true, "position": "right" },
    "data": [24, 38, 72, 91, 98]
  }]
})json"),
      echart("half-donut-echart", "Half donut (ECharts 6)", R"json({
  "title": { "text": "Budget Allocation" },
  "tooltip": { "formatter": "{a}<br/>{b}: {c} ({d}%)" },
  "series": [{
    "name": "Budget",
    "type": "pie",
    "radius": ["44%", "74%"],
    "center": ["50%", "72%"],
    "startAngle": 180,
    "endAngle": 360,
    "padAngle": 3,
    "selectedMode": "single",
    "itemStyle": { "borderRadius": 6 },
    "data": [
      { "name": "R&D", "value": 42 },
      { "name": "Cloud", "value": 28 },
      { "name": "Growth", "value": 18 },
      { "name": "Ops", "value": 12 }
    ]
  }]
})json"),
      echart("step-area-echart", "Stacked step area + MarkArea", R"json({
  "title": { "text": "Cluster Scaling Steps" },
  "tooltip": { "trigger": "axis" },
  "xAxis": { "type": "category", "data": ["00:00", "04:00", "08:00", "12:00", "16:00", "20:00"] },
  "yAxis": { "type": "value", "name": "Nodes", "nameLocation": "middle", "nameGap": 36 },
  "series": [
    {
      "name": "API",
      "type": "line",
      "stack": "cap",
      "step": "middle",
      "areaStyle": { "opacity": 0.28 },
      "data": [8, 8, 16, 24, 20, 12],
      "markArea": { "data": [[{ "name": "Peak", "xAxis": "08:00" }, { "xAxis": "16:00" }]] }
    },
    {
      "name": "Workers",
      "type": "line",
      "stack": "cap",
      "step": "middle",
      "areaStyle": { "opacity": 0.25 },
      "data": [4, 6, 12, 18, 14, 8]
    }
  ]
})json"),
      echart("candlestick-markers-echart", "Candlestick + MarkPoint", R"json({
  "title": { "text": "Session Price Action" },
  "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu", "Fri"] },
  "yAxis": { "type": "value", "scale": true },
  "series": [{
    "name": "OHLC",
    "type": "candlestick",
    "barWidth": 16,
    "itemStyle": { "borderColorDoji": "#f59e0b" },
    "data": [
      [102, 110, 99, 113],
      [110, 106, 103, 114],
      [106, 106, 101, 111],
      [107, 118, 105, 121],
      [118, 115, 112, 122]
    ],
    "markPoint": {
      "symbol": "diamond",
      "data": [
        { "type": "max", "name": "High" },
        { "type": "min", "name": "Low" }
      ]
    },
    "markLine": { "data": [{ "type": "average", "name": "Avg" }] }
  }]
})json"),
      echart("bar3d-echart", "3D Bar matrix (ECharts-GL)", R"json({
  "title": { "text": "3D Hourly Load Matrix" },
  "visualMap": { "min": 0, "max": 100, "inRange": { "color": ["#313695", "#4575b4", "#74add1", "#fee090", "#f46d43", "#a50026"] } },
  "xAxis3D": { "type": "category", "name": "Day", "data": ["Mon", "Tue", "Wed", "Thu", "Fri"] },
  "yAxis3D": { "type": "category", "name": "Zone", "data": ["US", "EU", "AP"] },
  "zAxis3D": { "type": "value", "name": "Load" },
  "grid3D": { "viewControl": { "alpha": 26, "beta": 36 } },
  "series": [{
    "name": "Load",
    "type": "bar3D",
    "shading": "lambert",
    "data": [
      [0, 0, 28], [1, 0, 44], [2, 0, 62], [3, 0, 78], [4, 0, 54],
      [0, 1, 36], [1, 1, 68], [2, 1, 86], [3, 1, 72], [4, 1, 48],
      [0, 2, 22], [1, 2, 52], [2, 2, 94], [3, 2, 84], [4, 2, 66]
    ]
  }]
})json"),
      echart("bar3d-stack-echart", "3D Stacked bars (ECharts-GL)", R"json({
  "title": { "text": "3D Stacked Compute + Storage" },
  "legend": { "show": true },
  "xAxis3D": { "type": "category", "name": "Quarter", "data": ["Q1", "Q2", "Q3", "Q4"] },
  "yAxis3D": { "type": "category", "name": "Tier", "data": ["Edge", "Core"] },
  "zAxis3D": { "type": "value", "name": "TB" },
  "grid3D": { "viewControl": { "alpha": 24, "beta": 34 } },
  "series": [
    {
      "name": "Compute",
      "type": "bar3D",
      "stack": "infra",
      "data": [[0,0,22],[1,0,34],[2,0,46],[3,0,52],[0,1,30],[1,1,42],[2,1,58],[3,1,66]]
    },
    {
      "name": "Storage",
      "type": "bar3D",
      "stack": "infra",
      "label": { "show": true },
      "data": [[0,0,18],[1,0,24],[2,0,28],[3,0,36],[0,1,24],[1,1,32],[2,1,40],[3,1,44]]
    }
  ]
})json"),
      echart("surface3d-echart", "3D Equation surface (ECharts-GL)", R"json({
  "title": { "text": "3D Sombrero Ripple Surface (Equation)" },
  "visualMap": { "min": -0.35, "max": 1.0, "inRange": { "color": ["#313695", "#4575b4", "#74add1", "#fee090", "#f46d43", "#a50026"] } },
  "xAxis3D": { "type": "value", "name": "X" },
  "yAxis3D": { "type": "value", "name": "Y" },
  "zAxis3D": { "type": "value", "name": "Z" },
  "grid3D": { "viewControl": { "alpha": 28, "beta": 38 } },
  "series": [{
    "name": "Ripple",
    "type": "surface",
    "wireframe": { "show": true },
    "equation": {
      "x": { "min": -3.0, "max": 3.0, "step": 0.5 },
      "y": { "min": -3.0, "max": 3.0, "step": 0.5 },
      "expr": "sin(r * 2.1) / (r * 0.9 + 0.55)"
    }
  }]
})json"),
      echart("scatter3d-echart", "3D Shaded scatter (ECharts-GL)", R"json({
  "title": { "text": "3D Latency-Throughput-Memory" },
  "xAxis3D": { "type": "value", "name": "Latency" },
  "yAxis3D": { "type": "value", "name": "Memory" },
  "zAxis3D": { "type": "value", "name": "QPS" },
  "grid3D": { "viewControl": { "alpha": 24, "beta": 32 } },
  "series": [
    {
      "name": "Cluster A",
      "type": "scatter3D",
      "symbolSize": 13,
      "data": [[12, 24, 82], [18, 30, 74], [25, 42, 66], [32, 36, 58], [20, 50, 70]]
    },
    {
      "name": "Cluster B",
      "type": "scatter3D",
      "symbolSize": 13,
      "data": [[52, 64, 42], [64, 72, 34], [74, 58, 28], [68, 80, 22], [58, 70, 38]]
    }
  ]
})json"),
      echart("line3d-echart", "3D Parametric helix (ECharts-GL)", R"json({
  "title": { "text": "3D Orbital Helix Trajectory" },
  "xAxis3D": { "type": "value", "name": "X" },
  "yAxis3D": { "type": "value", "name": "Y" },
  "zAxis3D": { "type": "value", "name": "Altitude" },
  "grid3D": { "viewControl": { "alpha": 24, "beta": 38 } },
  "series": [{
    "name": "Orbit",
    "type": "line3D",
    "lineStyle": { "width": 2.6 },
    "data": [
      [1.0, 0.0, 0], [0.7, 0.7, 10], [0.0, 1.0, 20], [-0.7, 0.7, 30],
      [-1.0, 0.0, 40], [-0.7, -0.7, 50], [0.0, -1.0, 60], [0.7, -0.7, 70],
      [1.0, 0.0, 80], [0.7, 0.7, 90], [0.0, 1.0, 100]
    ]
  }]
})json"),
      echart("globe3d-echart", "3D Earth globe + Flights (ECharts-GL)", R"json({
  "title": { "text": "Global Backbone Routes (3D Globe)", "textStyle": { "color": "#f8fafc" } },
  "globe": {
    "environment": "starfield",
    "viewControl": { "alpha": 16, "beta": 10 }
  },
  "series": [
    {
      "name": "Routes",
      "type": "lines3D",
      "coordinateSystem": "globe",
      "effect": { "show": true, "symbolSize": 7, "trailLength": 0.26 },
      "lineStyle": { "color": "#38bdf8", "width": 2.0 },
      "data": [
        { "name": "New York -> London", "value": 98, "coords": [[-74, 40], [0, 51]] },
        { "name": "London -> Cairo", "value": 84, "coords": [[0, 51], [31, 30]] },
        { "name": "New York -> Sao Paulo", "value": 76, "coords": [[-74, 40], [-46, -23]] },
        { "name": "Sao Paulo -> Cape Town", "value": 71, "coords": [[-46, -23], [18, -33]] }
      ]
    },
    {
      "name": "Hubs",
      "type": "scatter3D",
      "coordinateSystem": "globe",
      "symbolSize": 12,
      "data": [
        { "name": "New York", "value": [-74, 40, 95] },
        { "name": "London", "value": [0, 51, 92] },
        { "name": "Cairo", "value": [31, 30, 74] },
        { "name": "Sao Paulo", "value": [-46, -23, 80] },
        { "name": "Cape Town", "value": [18, -33, 68] }
      ]
    }
  ]
})json"),
      echart("torus3d-echart", "3D Parametric torus (ECharts-GL)", R"json({
  "title": { "text": "3D Parametric Torus Surface" },
  "visualMap": { "min": -0.7, "max": 0.7, "inRange": { "color": ["#313695", "#4575b4", "#74add1", "#fee090", "#f46d43", "#a50026"] } },
  "xAxis3D": { "type": "value" },
  "yAxis3D": { "type": "value" },
  "zAxis3D": { "type": "value" },
  "grid3D": {
    "viewControl": { "alpha": 32, "beta": 40 },
    "light": { "main": { "alpha": 55, "beta": 35, "intensity": 1.2 }, "ambient": { "intensity": 0.45 } }
  },
  "series": [{
    "name": "Torus",
    "type": "surface",
    "parametric": true,
    "wireframe": { "show": true },
    "parametricEquation": { "preset": "torus" }
  }]
})json"),
      echart("graph3d-echart", "3D Force network (graph3D)", R"json({
  "title": { "text": "3D Service Mesh Topology" },
  "series": [{
    "name": "Mesh",
    "type": "graph3D",
    "layout": "force",
    "categories": [
      { "name": "Gateway" },
      { "name": "Service" },
      { "name": "Store" }
    ],
    "data": [
      { "name": "Ingress", "value": 90, "category": 0, "symbolSize": 22 },
      { "name": "Auth", "value": 72, "category": 1, "symbolSize": 18 },
      { "name": "Orders", "value": 85, "category": 1, "symbolSize": 20 },
      { "name": "Search", "value": 78, "category": 1, "symbolSize": 19 },
      { "name": "Billing", "value": 64, "category": 1, "symbolSize": 17 },
      { "name": "Redis", "value": 60, "category": 2, "symbolSize": 16 },
      { "name": "Postgres", "value": 88, "category": 2, "symbolSize": 20 },
      { "name": "VectorDB", "value": 70, "category": 2, "symbolSize": 18 }
    ],
    "links": [
      { "source": "Ingress", "target": "Auth" },
      { "source": "Ingress", "target": "Orders" },
      { "source": "Ingress", "target": "Search" },
      { "source": "Auth", "target": "Redis" },
      { "source": "Orders", "target": "Billing" },
      { "source": "Orders", "target": "Postgres" },
      { "source": "Billing", "target": "Postgres" },
      { "source": "Search", "target": "VectorDB" },
      { "source": "Search", "target": "Redis" }
    ]
  }]
})json"),
      echart("ortho-bevel3d-echart", "3D Orthographic beveled bars + polyhedra", R"json({
  "title": { "text": "Orthographic 3D Stage (Bevels + Glyphs)" },
  "xAxis3D": { "type": "category", "data": ["Compute", "Storage", "Network", "Edge"] },
  "yAxis3D": { "type": "category", "data": ["US-East", "EU-West", "AP-South"] },
  "zAxis3D": { "type": "value", "name": "Util %" },
  "grid3D": {
    "viewControl": { "projection": "orthographic", "orthographicSize": 96, "alpha": 30, "beta": 42 },
    "light": { "main": { "alpha": 55, "beta": 35, "intensity": 1.15, "shadow": true } }
  },
  "series": [
    {
      "name": "Capacity",
      "type": "bar3D",
      "bevelSize": 0.35,
      "shading": "realistic",
      "data": [
        [0, 0, 72], [1, 0, 54], [2, 0, 88], [3, 0, 41],
        [0, 1, 63], [1, 1, 82], [2, 1, 47], [3, 1, 69],
        [0, 2, 91], [1, 2, 58], [2, 2, 75], [3, 2, 84]
      ]
    },
    {
      "name": "Alerts",
      "type": "scatter3D",
      "symbol": "octahedron",
      "symbolSize": 16,
      "dropLines": false,
      "itemStyle": { "color": "#f97316" },
      "data": [
        { "name": "Peak Net", "value": [2, 0, 96] },
        { "name": "Peak Compute", "value": [0, 2, 98] }
      ]
    }
  ]
})json"),
      echart("flowgl-echart", "3D Vector flow streamlines (flowGL)", R"json({
  "title": { "text": "Twin-Vortex Dipole Flow Field (flowGL)" },
  "visualMap": { "min": 0, "max": 2.4, "inRange": { "color": ["#1d4ed8", "#06b6d4", "#10b981", "#f59e0b", "#ef4444"] } },
  "series": [{
    "name": "Velocity",
    "type": "flowGL",
    "gridX": 10,
    "gridY": 8,
    "steps": 14,
    "elevation": 0.32,
    "equation": { "preset": "dipole", "x": { "min": -2.8, "max": 2.8 }, "y": { "min": -2.0, "max": 2.0 } }
  }]
})json"),
      echart("polygons3d-echart", "3D City blocks (polygons3D)", R"json({
  "title": { "text": "3D Campus Skyline (polygons3D)" },
  "visualMap": { "min": 15, "max": 120, "inRange": { "color": ["#60a5fa", "#34d399", "#fbbf24", "#f97316", "#ef4444"] } },
  "geo3D": {
    "viewControl": { "alpha": 32, "beta": 36 },
    "light": { "main": { "alpha": 52, "beta": 32, "intensity": 1.15, "shadow": true } }
  },
  "series": [{
    "name": "Buildings",
    "type": "polygons3D",
    "shading": "realistic",
    "label": { "show": true, "fontSize": 9 },
    "data": [
      { "name": "HQ Tower", "height": 115, "coords": [[0, 0], [2.2, 0], [2.2, 2.0], [0, 2.0]] },
      { "name": "Lab North", "height": 74, "coords": [[3.0, 0.2], [5.4, 0.2], [5.0, 2.4], [3.2, 2.4]] },
      { "name": "Data Hall", "height": 52, "coords": [[0.2, 3.0], [3.2, 3.0], [3.2, 4.8], [0.2, 4.8]] },
      { "name": "Atrium", "height": 34, "coords": [[4.0, 3.0], [6.2, 3.2], [5.8, 5.2], [3.8, 4.8]] },
      { "name": "Observatory", "height": 92, "coords": [[6.6, 0.8], [8.2, 1.2], [8.0, 3.4], [6.4, 3.0]] }
    ]
  }]
})json"),
      echart("surface-projection3d-echart", "3D Peaks + Floor contour projection", R"json({
  "title": { "text": "3D Peaks Surface + Floor Projection" },
  "visualMap": { "min": -5, "max": 8, "inRange": { "color": ["#313695", "#4575b4", "#74add1", "#fee090", "#f46d43", "#a50026"] } },
  "xAxis3D": { "type": "value", "name": "X" },
  "yAxis3D": { "type": "value", "name": "Y" },
  "zAxis3D": { "type": "value", "name": "Z" },
  "grid3D": {
    "splitArea": { "show": true },
    "axisPointer": { "show": true },
    "viewControl": { "alpha": 28, "beta": 38 }
  },
  "series": [{
    "name": "Peaks",
    "type": "surface",
    "groundProjection": { "show": true, "opacity": 0.44 },
    "wireframe": { "show": true },
    "equation": { "preset": "peaks", "x": { "min": -2.5, "max": 2.5, "step": 0.45 }, "y": { "min": -2.5, "max": 2.5, "step": 0.45 } }
  }]
})json"),
      echart("dataset3d-echart", "3D Dataset + encode + Isometric preset", R"json({
  "title": { "text": "3D Dataset Encode (Isometric View)" },
  "dataset": {
    "source": [
      ["service", "region", "throughput", "p99"],
      ["API", "US", 82, 18],
      ["API", "EU", 68, 14],
      ["Auth", "US", 55, 11],
      ["Auth", "EU", 61, 12],
      ["Search", "US", 94, 22],
      ["Search", "EU", 76, 16]
    ]
  },
  "xAxis3D": { "type": "category", "data": ["API", "Auth", "Search"] },
  "yAxis3D": { "type": "category", "data": ["US", "EU"] },
  "zAxis3D": { "type": "value", "name": "kRPS" },
  "grid3D": {
    "viewControl": { "preset": "isometric" },
    "light": { "main": { "alpha": 52, "beta": 35, "shadow": true } }
  },
  "series": [{
    "name": "Throughput",
    "type": "bar3D",
    "bevelSize": 0.3,
    "encode": { "x": "service", "y": "region", "z": "throughput", "itemName": "service" }
  }]
})json"),
      echart("map3d-echart", "3D China Map + Flight Routes (map3D)", R"json({
  "title": { "text": "3D China Regional Network (map3D + lines3D)" },
  "visualMap": { "min": 20, "max": 100, "show": false, "inRange": { "color": ["#93c5fd", "#3b82f6", "#1d4ed8", "#1e3a8a"] } },
  "geo3D": {
    "viewControl": { "alpha": 36, "beta": 12 },
    "light": { "main": { "alpha": 55, "beta": 28, "shadow": true } }
  },
  "series": [
    {
      "name": "Provinces",
      "type": "map3D",
      "map": "china",
      "shading": "realistic",
      "regionHeight": 0.16,
      "emphasis": { "itemStyle": { "areaColor": "#f59e0b" } },
      "data": [
        { "name": "北京", "value": 96 },
        { "name": "上海", "value": 94 },
        { "name": "广东", "value": 92 },
        { "name": "浙江", "value": 85 },
        { "name": "四川", "value": 78 },
        { "name": "新疆", "value": 52 },
        { "name": "山东", "value": 80 },
        { "name": "湖北", "value": 72 }
      ]
    },
    {
      "name": "AirLinks",
      "type": "lines3D",
      "effect": { "show": true, "symbolSize": 6 },
      "lineStyle": { "color": "#38bdf8", "width": 2.0 },
      "data": [
        { "name": "Beijing -> Shanghai", "value": 95, "coords": [[116.4, 39.9], [121.5, 31.2]] },
        { "name": "Beijing -> Shenzhen", "value": 90, "coords": [[116.4, 39.9], [114.1, 22.5]] },
        { "name": "Shanghai -> Chengdu", "value": 82, "coords": [[121.5, 31.2], [104.1, 30.7]] }
      ]
    }
  ]
})json"),
      echart("bar3d-cylinders-echart", "3D Log-scale hexagonal columns", R"json({
  "title": { "text": "3D Log-Scale Hexagonal Columns" },
  "xAxis3D": { "type": "category", "data": ["L1", "L2", "L3", "RAM", "NVMe"] },
  "yAxis3D": { "type": "category", "data": ["Read", "Write"], "inverse": true },
  "zAxis3D": { "type": "log", "min": 1, "max": 10000, "splitNumber": 4, "axisLabel": { "formatter": "{value} ns" } },
  "grid3D": {
    "viewControl": { "alpha": 26, "beta": 36 },
    "light": { "main": { "alpha": 50, "beta": 30, "shadow": true } }
  },
  "series": [{
    "name": "Latency",
    "type": "bar3D",
    "shape": "hex",
    "shading": "realistic",
    "data": [
      [0, 0, 2], [1, 0, 8], [2, 0, 35], [3, 0, 120], [4, 0, 8500],
      [0, 1, 3], [1, 1, 12], [2, 1, 52], [3, 1, 180], [4, 1, 9800]
    ]
  }]
})json"),
      echart("line3d-ribbon-echart", "3D Smooth spline + curtain ribbon", R"json({
  "title": { "text": "3D Smooth Trajectory Ribbon (line3D)" },
  "xAxis3D": { "type": "value", "name": "Time" },
  "yAxis3D": { "type": "value", "name": "Drift" },
  "zAxis3D": { "type": "value", "name": "Gain" },
  "grid3D": { "splitArea": { "show": true }, "viewControl": { "alpha": 28, "beta": 40 } },
  "series": [{
    "name": "Signal",
    "type": "line3D",
    "smooth": true,
    "lineStyle": { "color": "#0ea5e9", "width": 2.6 },
    "areaStyle": { "opacity": 0.28 },
    "data": [
      [0, 0.2, 22], [1, 0.9, 48], [2, 1.4, 76], [3, 0.6, 54],
      [4, -0.4, 88], [5, -1.1, 64], [6, -0.3, 95], [7, 0.8, 72]
    ]
  }]
})json"),
      echart("pie3d-echart", "3D Extruded donut (pie3D)", R"json({
  "title": { "text": "3D Cloud Spend Mix (pie3D)" },
  "series": [{
    "name": "Spend",
    "type": "pie3D",
    "radius": ["42%", "78%"],
    "depth": 0.36,
    "roseType": "height",
    "selectedMode": "single",
    "selectedOffset": 14,
    "padAngle": 2,
    "data": [
      { "name": "Compute", "value": 42, "selected": true },
      { "name": "Storage", "value": 26 },
      { "name": "Network", "value": 18 },
      { "name": "AI/GPU", "value": 34 }
    ]
  }]
})json"),
      echart("bar3d-markers-echart", "3D Bars + markPoint & threshold markLine", R"json({
  "title": { "text": "3D SLA Threshold & Peak Beacon" },
  "xAxis3D": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu"] },
  "yAxis3D": { "type": "category", "data": ["US", "EU", "AP"] },
  "zAxis3D": { "type": "value", "name": "ms" },
  "grid3D": {
    "viewControl": { "alpha": 26, "beta": 34 },
    "light": { "main": { "alpha": 50, "beta": 35, "shadow": true } }
  },
  "series": [{
    "name": "Latency",
    "type": "bar3D",
    "bevelSize": 0.28,
    "data": [
      [0, 0, 42], [1, 0, 58], [2, 0, 94], [3, 0, 51],
      [0, 1, 36], [1, 1, 49], [2, 1, 63], [3, 1, 44],
      [0, 2, 55], [1, 2, 72], [2, 2, 81], [3, 2, 60]
    ],
    "markPoint": {
      "itemStyle": { "color": "#f97316" },
      "data": [{ "type": "max", "name": "Peak" }]
    },
    "markLine": {
      "lineStyle": { "color": "#ef4444", "width": 1.8 },
      "data": [{ "zAxis": 75, "name": "SLA 75ms" }]
    }
  }]
})json"),
      echart("voxel3d-echart", "3D Volumetric voxel heatmap (voxel3D)", R"json({
  "title": { "text": "3D Thermal Rack Voxels (voxel3D)" },
  "visualMap": { "min": 20, "max": 95, "inRange": { "color": ["#2563eb", "#06b6d4", "#10b981", "#f59e0b", "#ef4444"] } },
  "xAxis3D": { "type": "category", "data": ["Rack1", "Rack2", "Rack3"] },
  "yAxis3D": { "type": "category", "data": ["RowA", "RowB", "RowC"] },
  "zAxis3D": { "type": "value", "min": 0, "max": 4, "name": "Tier" },
  "grid3D": { "viewControl": { "alpha": 26, "beta": 38 } },
  "series": [{
    "name": "Temp C",
    "type": "voxel3D",
    "threshold": 30,
    "voxelSize": 0.72,
    "itemStyle": { "opacity": 0.88 },
    "data": [
      [0, 0, 1, 34], [1, 0, 1, 48], [2, 0, 1, 62],
      [0, 1, 1, 42], [1, 1, 1, 78], [2, 1, 1, 56],
      [0, 1, 2, 52], [1, 1, 2, 92], [2, 1, 2, 74],
      [1, 2, 2, 68], [1, 1, 3, 86], [2, 2, 3, 45],
      [0, 2, 1, 22]
    ]
  }]
})json"),
      echart("scatter3d-markarea-echart", "3D Scatter + markArea bounding volume", R"json({
  "title": { "text": "3D Anomaly Zone (markArea Volume)" },
  "xAxis3D": { "type": "value", "name": "CPU %" },
  "yAxis3D": { "type": "value", "name": "Mem %" },
  "zAxis3D": { "type": "value", "name": "Err/s" },
  "grid3D": { "splitArea": { "show": true }, "viewControl": { "alpha": 26, "beta": 36 } },
  "series": [{
    "name": "Nodes",
    "type": "scatter3D",
    "symbol": "sphere",
    "symbolSize": 13,
    "data": [
      [22, 30, 2], [28, 36, 4], [35, 42, 6], [48, 50, 9],
      [74, 76, 42], [82, 84, 58], [88, 79, 51], [79, 88, 63]
    ],
    "markArea": {
      "itemStyle": { "color": "#ef4444", "opacity": 0.14 },
      "data": [
        [
          { "name": "Hotspot Zone", "coord": [68, 68, 32] },
          { "coord": [94, 94, 68] }
        ]
      ]
    },
    "markPoint": {
      "itemStyle": { "color": "#f97316" },
      "data": [{ "type": "max", "name": "Peak Err" }]
    }
  }]
})json"),
      echart("stock-kline-volume-echart", "Stock K-Line + MA5/MA10 + Volume (ECharts)", R"json({
  "title": { "text": "Stock K-Line + MA + Volume" },
  "legend": { "show": true, "top": 24 },
  "tooltip": { "trigger": "axis", "axisPointer": { "type": "cross" } },
  "axisPointer": { "link": [{ "xAxisIndex": "all" }] },
  "grid": [
    { "left": "11%", "right": "6%", "top": "18%", "height": "46%" },
    { "left": "11%", "right": "6%", "top": "70%", "height": "16%" }
  ],
  "xAxis": [
    { "type": "category", "gridIndex": 0, "data": ["01-02","01-03","01-04","01-05","01-08","01-09","01-10","01-11","01-12","01-15","01-16","01-17"], "axisLabel": { "show": false } },
    { "type": "category", "gridIndex": 1, "data": ["01-02","01-03","01-04","01-05","01-08","01-09","01-10","01-11","01-12","01-15","01-16","01-17"] }
  ],
  "yAxis": [
    { "type": "value", "gridIndex": 0, "scale": true, "splitArea": { "show": true } },
    { "type": "value", "gridIndex": 1, "splitNumber": 2, "axisLabel": { "show": false } }
  ],
  "dataZoom": [
    { "type": "inside", "xAxisIndex": [0, 1], "start": 0, "end": 100 },
    { "type": "slider", "xAxisIndex": [0, 1], "bottom": 4, "height": 16, "start": 0, "end": 100 }
  ],
  "series": [
    {
      "name": "K-Line",
      "type": "candlestick",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "data": [
        [102.0, 106.5, 100.8, 108.0],
        [106.5, 104.2, 103.0, 109.1],
        [104.2, 111.0, 103.5, 112.4],
        [111.0, 114.8, 109.2, 116.5],
        [114.8, 112.0, 110.5, 115.8],
        [112.0, 118.4, 111.2, 119.6],
        [118.4, 121.5, 117.0, 123.2],
        [121.5, 117.8, 116.2, 122.4],
        [117.8, 119.2, 115.8, 120.9],
        [119.2, 124.6, 118.4, 126.0],
        [124.6, 122.0, 120.5, 125.8],
        [122.0, 128.5, 121.2, 130.2]
      ],
      "markPoint": {
        "data": [
          { "name": "High", "type": "max", "valueDim": "highest" },
          { "name": "Low", "type": "min", "valueDim": "lowest" }
        ]
      },
      "markLine": { "data": [{ "type": "average", "valueDim": "close", "name": "Avg" }] }
    },
    {
      "name": "MA5",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "smooth": true,
      "showSymbol": false,
      "lineStyle": { "color": "#f59e0b", "width": 1.6 },
      "data": [106.5, 105.4, 107.2, 109.1, 109.7, 112.1, 115.5, 116.9, 117.8, 120.3, 121.0, 122.4]
    },
    {
      "name": "MA10",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "smooth": true,
      "showSymbol": false,
      "lineStyle": { "color": "#3b82f6", "width": 1.6 },
      "data": [106.5, 105.4, 107.2, 109.1, 109.7, 111.2, 112.6, 113.3, 114.0, 115.0, 116.6, 119.0]
    },
    {
      "name": "Volume",
      "type": "bar",
      "xAxisIndex": 1,
      "yAxisIndex": 1,
      "data": [
        { "value": 420, "itemStyle": { "color": "#eb5454" } },
        { "value": 310, "itemStyle": { "color": "#47b262" } },
        { "value": 580, "itemStyle": { "color": "#eb5454" } },
        { "value": 640, "itemStyle": { "color": "#eb5454" } },
        { "value": 390, "itemStyle": { "color": "#47b262" } },
        { "value": 720, "itemStyle": { "color": "#eb5454" } },
        { "value": 690, "itemStyle": { "color": "#eb5454" } },
        { "value": 480, "itemStyle": { "color": "#47b262" } },
        { "value": 410, "itemStyle": { "color": "#eb5454" } },
        { "value": 790, "itemStyle": { "color": "#eb5454" } },
        { "value": 520, "itemStyle": { "color": "#47b262" } },
        { "value": 860, "itemStyle": { "color": "#eb5454" } }
      ]
    }
  ]
})json"),
      echart("stock-macd-bollinger-echart", "Stock Bollinger + MACD 3-Pane Terminal", R"json({
  "title": { "text": "Bollinger Bands + MACD Quant Terminal" },
  "tooltip": { "trigger": "axis", "axisPointer": { "type": "cross" } },
  "axisPointer": { "link": [{ "xAxisIndex": "all" }] },
  "grid": [
    { "left": "11%", "right": "6%", "top": "14%", "height": "42%" },
    { "left": "11%", "right": "6%", "top": "60%", "height": "14%" },
    { "left": "11%", "right": "6%", "top": "78%", "height": "15%" }
  ],
  "xAxis": [
    { "type": "category", "gridIndex": 0, "data": ["D1","D2","D3","D4","D5","D6","D7","D8","D9","D10"], "axisLabel": { "show": false } },
    { "type": "category", "gridIndex": 1, "data": ["D1","D2","D3","D4","D5","D6","D7","D8","D9","D10"], "axisLabel": { "show": false } },
    { "type": "category", "gridIndex": 2, "data": ["D1","D2","D3","D4","D5","D6","D7","D8","D9","D10"] }
  ],
  "yAxis": [
    { "type": "value", "gridIndex": 0, "scale": true },
    { "type": "value", "gridIndex": 1, "splitNumber": 2, "axisLabel": { "show": false } },
    { "type": "value", "gridIndex": 2, "splitNumber": 2 }
  ],
  "series": [
    {
      "name": "Hollow K",
      "type": "candlestick",
      "hollow": true,
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "data": [
        [50, 53, 48.5, 54.2], [53, 51.5, 50.2, 54.0], [51.5, 56.0, 51.0, 57.4],
        [56.0, 58.5, 55.0, 59.8], [58.5, 55.2, 54.4, 59.0], [55.2, 59.6, 54.8, 60.8],
        [59.6, 62.4, 58.8, 63.5], [62.4, 60.1, 59.2, 63.0], [60.1, 64.0, 59.5, 65.2],
        [64.0, 66.8, 63.2, 67.6]
      ]
    },
    {
      "name": "BOLL Upper",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "smooth": true,
      "showSymbol": false,
      "lineStyle": { "color": "#94a3b8", "width": 1.2, "type": "dashed" },
      "data": [55, 56, 58.5, 61, 61.5, 62.5, 65, 65.5, 67, 69]
    },
    {
      "name": "BOLL Lower",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "smooth": true,
      "showSymbol": false,
      "lineStyle": { "color": "#94a3b8", "width": 1.2, "type": "dashed" },
      "data": [47, 48, 49.5, 52, 52.5, 53.5, 56, 56.5, 58, 60]
    },
    {
      "name": "Vol",
      "type": "bar",
      "xAxisIndex": 1,
      "yAxisIndex": 1,
      "itemStyle": { "color": "#64748b" },
      "data": [240, 190, 380, 420, 290, 460, 510, 320, 550, 620]
    },
    {
      "name": "MACD",
      "type": "bar",
      "xAxisIndex": 2,
      "yAxisIndex": 2,
      "data": [
        { "value": -0.6, "itemStyle": { "color": "#47b262" } },
        { "value": -0.3, "itemStyle": { "color": "#47b262" } },
        { "value": 0.4, "itemStyle": { "color": "#eb5454" } },
        { "value": 0.9, "itemStyle": { "color": "#eb5454" } },
        { "value": 0.3, "itemStyle": { "color": "#eb5454" } },
        { "value": 0.8, "itemStyle": { "color": "#eb5454" } },
        { "value": 1.4, "itemStyle": { "color": "#eb5454" } },
        { "value": 0.7, "itemStyle": { "color": "#eb5454" } },
        { "value": 1.2, "itemStyle": { "color": "#eb5454" } },
        { "value": 1.7, "itemStyle": { "color": "#eb5454" } }
      ]
    },
    {
      "name": "DIF",
      "type": "line",
      "xAxisIndex": 2,
      "yAxisIndex": 2,
      "showSymbol": false,
      "lineStyle": { "color": "#f59e0b", "width": 1.5 },
      "data": [-0.4, -0.2, 0.3, 0.8, 0.6, 0.9, 1.3, 1.0, 1.4, 1.8]
    },
    {
      "name": "DEA",
      "type": "line",
      "xAxisIndex": 2,
      "yAxisIndex": 2,
      "showSymbol": false,
      "lineStyle": { "color": "#3b82f6", "width": 1.5 },
      "data": [-0.1, -0.05, 0.1, 0.35, 0.45, 0.5, 0.6, 0.65, 0.8, 0.95]
    }
  ]
})json"),
      echart("stock-intraday-echart", "Stock Intraday Time-Sharing (分时图)", R"json({
  "title": { "text": "Intraday Time-Sharing + Avg + Volume" },
  "tooltip": { "trigger": "axis", "axisPointer": { "type": "cross" } },
  "axisPointer": { "link": [{ "xAxisIndex": "all" }] },
  "grid": [
    { "left": "11%", "right": "6%", "top": "16%", "height": "50%" },
    { "left": "11%", "right": "6%", "top": "72%", "height": "18%" }
  ],
  "xAxis": [
    { "type": "category", "gridIndex": 0, "data": ["09:30","09:45","10:00","10:15","10:30","11:00","11:30","13:15","13:45","14:15","14:45","15:00"], "axisLabel": { "show": false } },
    { "type": "category", "gridIndex": 1, "data": ["09:30","09:45","10:00","10:15","10:30","11:00","11:30","13:15","13:45","14:15","14:45","15:00"] }
  ],
  "yAxis": [
    { "type": "value", "gridIndex": 0, "scale": true },
    { "type": "value", "gridIndex": 1, "splitNumber": 2, "axisLabel": { "show": false } }
  ],
  "series": [
    {
      "name": "Price",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "showSymbol": false,
      "lineStyle": { "color": "#2563eb", "width": 2.0 },
      "areaStyle": { "color": "#3b82f6", "opacity": 0.18 },
      "data": [148.2, 149.1, 150.4, 149.6, 151.2, 152.0, 151.4, 152.8, 153.6, 152.9, 154.2, 154.8],
      "markLine": { "lineStyle": { "color": "#94a3b8" }, "data": [{ "yAxis": 148.5, "name": "Prev Close" }] }
    },
    {
      "name": "Avg",
      "type": "line",
      "xAxisIndex": 0,
      "yAxisIndex": 0,
      "showSymbol": false,
      "lineStyle": { "color": "#f59e0b", "width": 1.4 },
      "data": [148.2, 148.7, 149.2, 149.3, 149.7, 150.1, 150.3, 150.6, 150.9, 151.1, 151.4, 151.7]
    },
    {
      "name": "Vol",
      "type": "bar",
      "xAxisIndex": 1,
      "yAxisIndex": 1,
      "itemStyle": { "color": "#60a5fa" },
      "data": [85, 62, 74, 48, 92, 68, 54, 71, 88, 63, 96, 118]
    }
  ]
})json"),
      echart("stock-ohlc-echart", "Stock OHLC Tick Bars (dataset + encode)", R"json({
  "title": { "text": "Western OHLC Bars (dataset + encode)" },
  "dataset": {
    "source": [
      ["date", "open", "close", "low", "high"],
      ["2025-01-02", 182.0, 186.5, 180.4, 187.8],
      ["2025-01-03", 186.5, 184.2, 183.1, 188.0],
      ["2025-01-06", 184.2, 189.4, 183.8, 191.2],
      ["2025-01-07", 189.4, 192.8, 188.0, 194.5],
      ["2025-01-08", 192.8, 190.1, 188.6, 193.6],
      ["2025-01-09", 190.1, 195.4, 189.2, 196.8],
      ["2025-01-10", 195.4, 198.2, 194.0, 200.1]
    ]
  },
  "xAxis": { "type": "category", "data": ["01-02","01-03","01-06","01-07","01-08","01-09","01-10"] },
  "yAxis": { "type": "value", "scale": true },
  "series": [{
    "name": "AAPL",
    "type": "ohlc",
    "encode": { "x": 0, "y": [1, 2, 3, 4] },
    "itemStyle": { "color": "#16a34a", "color0": "#dc2626", "borderWidth": 2.2 }
  }]
})json"),
      echart("candlestick-horizontal-echart", "Horizontal Candlestick (ECharts 6)", R"json({
  "title": { "text": "Horizontal Candlestick Range" },
  "xAxis": { "type": "value", "scale": true },
  "yAxis": { "type": "category", "data": ["Q1", "Q2", "Q3", "Q4"] },
  "series": [{
    "name": "Index",
    "type": "candlestick",
    "layout": "horizontal",
    "data": [
      [210, 232, 202, 240],
      [232, 224, 218, 245],
      [224, 256, 220, 264],
      [256, 272, 248, 280]
    ]
  }]
})json"),
      infographic("grid", "Metric grid", "list-grid-badge-card", R"(
    - label Revenue
      desc Monthly recurring
      value 120
    - label Accounts
      desc Active teams
      value 84
    - label Renewals
      desc This quarter
      value 72
    - label Launches
      desc On schedule
      value 12)"),
      infographic("timeline", "Timeline", "sequence-timeline-simple", project_steps),
      infographic("roadmap", "Vertical roadmap", "sequence-roadmap-vertical-simple", project_steps),
      infographic("process", "Horizontal process", "list-row-horizontal-icon-arrow", project_steps),
      infographic("zigzag", "Zigzag steps", "sequence-snake-steps-simple", project_steps),
      infographic("circular", "Circular sequence", "sequence-circular-simple", project_steps),
      infographic("funnel", "Funnel", "sequence-funnel-simple", R"(
    - label Visits
      value 1600
    - label Trials
      value 380
    - label Activations
      value 180
    - label Paid
      value 64)"),
      infographic("infographic-pie", "Share of channels", "chart-pie-plain-text", mix),
      infographic("infographic-bar", "Channel comparison", "chart-bar-plain-text", mix),
      infographic("swot", "SWOT matrix", "compare-swot", R"(
    - label Strengths
      desc Fast delivery
    - label Weaknesses
      desc Limited capacity
    - label Opportunities
      desc New segments
    - label Threats
      desc Higher costs)"),
      infographic("tree", "Organization tree", "hierarchy-tree-tech-style-capsule-item", R"(
    - label Product
      children
        - label Engineering
          children
            - label Desktop
            - label Mobile
        - label Design
        - label Research)"),
      {"flowchart", "Release flowchart", Family::Mermaid, Kind::Flowchart, R"(flowchart TD
    A[Build] --> B{Tests pass?}
    B -->|Yes| C[Publish]
    B -->|No| D[Fix and retry]
    C --> E[Notify team]
)"},
      {"mindmap", "Product mind map", Family::Mermaid, Kind::Mindmap, R"(mindmap
Product
    Interfaces
        Desktop
        Mobile
    Delivery
        SDK
        Examples
)"},
      {"block", "Deployment blocks", Family::Mermaid, Kind::Block, R"(block-beta
  columns 2
  Web["Web gateway"]
  Queue["Job queue"]
  Worker["Worker"]
  Store["Artifact store"]
  Web --> Queue
  Worker --> Store
)"},
      {"c4", "System context", Family::Mermaid, Kind::C4, R"(C4Context
  Person(operator, "Operator")
  System(console, "Release console", "Schedules releases")
  System_Ext(notify, "Notification service")
  Rel(operator, console, "Schedules")
  Rel(console, notify, "Sends alerts")
)"},
      {"class", "Class diagram", Family::Mermaid, Kind::ClassDiagram, R"(classDiagram
  class Repository {
    +load()
    +save()
  }
  class SqlRepository {
    -connection
    +load()
  }
  SqlRepository --|> Repository
)"},
      {"er", "Entity relationships", Family::Mermaid, Kind::ER, R"(erDiagram
  CUSTOMER {
    int id PK
    string name
  }
  ORDER {
    int id PK
    int customerId FK
  }
  CUSTOMER ||--o{ ORDER : places
)"},
      {"gantt", "Release schedule", Family::Mermaid, Kind::Gantt, R"(gantt
  title Release plan
  dateFormat YYYY-MM-DD
  section Planning
  Discovery :done, discover, 2026-01-05, 4d
  Design :design, after discover, 5d
  section Delivery
  Implementation :active, impl, after design, 10d
  Verification :qa, after impl, 5d
  Launch :milestone, launch, after qa, 0d
)"},
      {"journey", "Customer journey", Family::Mermaid, Kind::Journey, R"(journey
  title First release
  section Onboarding
  Open console: 5: Operator
  Set up access: 3: Operator, Admin
  section Delivery
  Queue release: 4: Operator
  Confirm result: 5: Operator
)"},
      {"kanban", "Release board", Family::Mermaid, Kind::Kanban, R"(kanban
  backlog[Backlog]
    docs[Draft release notes]
    migrate[Plan migration]
  active[In progress]
    performance[Profile startup]
  done[Done]
    tests[Verify build]
)"},
      {"quadrant", "Priority matrix", Family::Mermaid, Kind::Quadrant, R"(quadrantChart
  title Delivery priorities
  x-axis Low effort --> High effort
  y-axis Low impact --> High impact
  quadrant-1 Plan
  quadrant-2 Do first
  quadrant-3 Defer
  quadrant-4 Revisit
  Search: [0.2, 0.75]
  Sync: [0.76, 0.70]
  Themes: [0.27, 0.22]
  Migration: [0.63, 0.30]
)"},
      {"sankey", "Traffic flow", Family::Mermaid, Kind::Sankey, R"(sankey-beta
Web,Gateway,60
Mobile,Gateway,40
Gateway,Cache,62
Gateway,Origin,38
)"},
      {"sequence", "Request sequence", Family::Mermaid, Kind::Sequence, R"(sequenceDiagram
  participant Client
  participant API
  participant Store
  Client->>API: Fetch project
  API->>Store: Read project
  Store-->>API: Project record
  API-->>Client: Return project
)"},
      {"state", "Release states", Family::Mermaid, Kind::StateDiagram, R"(stateDiagram-v2
  direction LR
  [*] --> Queued
  Queued --> Running: dispatch
  Running --> Published: complete
  Published --> [*]
)"},
      {"milestone-timeline", "Milestone timeline", Family::Mermaid, Kind::Timeline, R"(timeline
  title Product milestones
  section Initial release
    2024 : Prototype
    2025 : Public preview
  section Expansion
    2026 : Native gallery
         : Release toolkit
)"},
      {"xy", "Demand forecast", Family::Mermaid, Kind::XYChart, R"mermaid(xychart-beta
  title "Demand and capacity"
  x-axis [Jan, Feb, Mar, Apr, May, Jun]
  y-axis "Requests (k)" 0 --> 100
  bar [32, 46, 44, 61, 67, 77]
  line [40, 50, 55, 64, 75, 90]
)mermaid"},
      {"dependency-graph", "Directed dependencies", Family::DotGraph, Kind::Dot, R"(digraph dependencies {
  rankdir=LR;
  client [label="Client", shape=box, style=filled, fillcolor="#e3edff"];
  api [label="API", shape=box, style=filled, fillcolor="#e4f6ef"];
  cache [label="Cache", shape=box];
  database [label="Database", shape=box];
  client -> api;
  api -> cache [label="read"];
  api -> database [label="write"];
}
)"},
      {"clustered-graph", "Clustered graph", Family::DotGraph, Kind::Dot, R"(digraph pipeline {
  subgraph cluster_input {
    label="Input";
    ingest [label="Ingest"];
    validate [label="Validate"];
    ingest -> validate;
  }
  subgraph cluster_output {
    label="Output";
    transform [label="Transform"];
    deliver [label="Deliver"];
    transform -> deliver;
  }
  validate -> transform;
}
)"},
      {"undirected-graph", "Undirected network (polyline)", Family::DotGraph, Kind::Dot, R"(graph mesh {
  rankdir=BT;
  node [shape=circle, fillcolor="#e3edff"];
  router -- desktop;
  router -- tablet;
  router -- phone;
  desktop -- tablet;
}
)", true},
      {"reverse-graph", "Right-to-left dependencies", Family::DotGraph, Kind::Dot, R"(digraph reverse {
  rankdir=RL;
  node [shape=box, fillcolor="#e4f6ef"];
  preview -> compiler;
  compiler -> source_file;
}
)"},
      {"node-shapes", "DOT node shapes", Family::DotGraph, Kind::Dot, R"(digraph shapes {
  node [fillcolor="#e3edff"];
  shape_ellipse [shape=ellipse, label=Ellipse];
  shape_box [shape=box, label=Box];
  shape_circle [shape=circle, label=Circle];
  shape_diamond [shape=diamond, label=Diamond];
  shape_record [shape=record, label="Name|Value"];
  shape_plain [shape=plaintext, label=Plaintext];
  shape_double [shape=doublecircle, label=Double];
  shape_triangle [shape=triangle, label=Triangle];
  shape_hex [shape=hexagon, label=Hexagon];
  shape_para [shape=parallelogram, label=Parallelogram];
  shape_cyl [shape=cylinder, label=Cylinder];
  shape_note [shape=note, label=Note];
  shape_component [shape=component, label=Component];
  shape_folder [shape=folder, label=Folder];
  shape_ellipse -> shape_box; shape_box -> shape_circle; shape_circle -> shape_diamond;
  shape_record -> shape_plain; shape_plain -> shape_double; shape_double -> shape_triangle;
  shape_hex -> shape_para; shape_para -> shape_cyl;
  shape_note -> shape_component; shape_component -> shape_folder;
}
)"},
  };
    for (auto &sample : list) sample.category = resolve_category(sample);
    return list;
  }();
  return catalog;
}

const std::vector<Category> &categories() {
  static const std::vector<Category> list{
      // gChart
      {"basic", "Basic & Trend", Family::gChart},
      {"stock", "Stock & Finance", Family::gChart},
      {"maps", "Maps & Geo", Family::gChart},
      {"statistical", "Stats & Heatmap", Family::gChart},
      {"hierarchy", "Hierarchy & Flow", Family::gChart},
      {"indicators", "Gauges & Marks", Family::gChart},
      {"3d-bars", "3D Bars & Voxel", Family::gChart},
      {"3d-scatter", "3D Scatter & Lines", Family::gChart},
      {"3d-surfaces", "3D Surface & City", Family::gChart},
      // Infographic
      {"info-sequence", "Process & Timeline", Family::Infographic},
      {"info-charts", "Metrics & Charts", Family::Infographic},
      {"info-structure", "Matrix & Tree", Family::Infographic},
      // Mermaid
      {"mermaid-diagrams", "Diagrams & Graphs", Family::Mermaid},
      {"mermaid-planning", "Sequence & Plans", Family::Mermaid},
      {"mermaid-charts", "Analytical Charts", Family::Mermaid},
      // DotGraph
      {"dot-graphs", "Graphviz DOT", Family::DotGraph},
  };
  return list;
}

const Category *find_category(std::string_view id) {
  for (const auto &cat : categories()) {
    if (cat.id == id) return &cat;
  }
  return nullptr;
}

} // namespace chart_gallery
