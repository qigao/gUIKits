# gChart ECharts 6.1.0 JSON Option Specification

`gChart` implements Apache ECharts 6.1.0's declarative JSON Option model in a native C++17 ECharts + ZRender engine compiling directly to **gCanvas**, **gUIkits RenderCommandList**, and **SVG** (with `<linearGradient>` / `<radialGradient>` `<defs>` and `<feDropShadow>` drop shadows across all three backends).

## 1. Basic Structure

```json
{
  "title": { "text": "Monthly Revenue Analytics" },
  "tooltip": { "trigger": "axis" },
  "legend": { "show": true },
  "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar", "Apr"] },
  "yAxis": { "type": "value" },
  "series": [
    {
      "name": "Revenue",
      "type": "bar",
      "itemStyle": { "borderRadius": [6, 6, 0, 0] },
      "data": [35, 84, 45, 66]
    }
  ]
}
```

## 2. Supported Coordinate Systems (8 / 8)

| Coordinate System | Description |
|---|---|
| `cartesian2d` (`grid` + `xAxis`/`yAxis`) | `category`, `value`, `log`, ISO-8601 `time` scales, `alignTicks`, `breaks` (axis breaks), `splitArea`, `minorTick`/`minorSplitLine`, `axisLabel.rotate`/`formatter`, `axisLine.symbol: ["none","arrow"]`, `nameLocation`/`nameGap`/`nameTextStyle` |
| `polar` (`polar` + `radiusAxis`/`angleAxis`) | Radial coordinate system for polar `bar` (stacked + `roundCap` + `showBackground`), `line`, `scatter`, `effectScatter` |
| `radar` | Polygon or circle radar coordinate system with `indicator[]` (`color`), `axisName.formatter`, and `splitArea` |
| `geo` | Mercator GeoJSON projection (`registerMap`, inline `geoJson`, or per-datum `geometry`) with interactive `roam` zoom/pan |
| `singleAxis` | Horizontal or vertical single axis (`category`/`value`/`time`/`log`), supporting `themeRiver` and `scatter` |
| `parallel` (`parallel` + `parallelAxis`) | Multi-dimension parallel axes (`horizontal`/`vertical`) for `parallel` series |
| `calendar` | Leap-year-accurate date grid (`range`, `cellSize`, `orient`), supporting `heatmap`, `scatter`, and `pie` |
| `matrix` *(ECharts 6.1.0)* | Nested hierarchical `x`/`y` header trees + `corner`/`body` cells, supporting `heatmap`, `scatter`, and `pie` |
| `grid3D` (`xAxis3D`/`yAxis3D`/`zAxis3D`) *(ECharts-GL)* | Perspective 3D stage with adaptive back-walls, 360° drag orbit, wheel zoom, and Blinn-Phong lighting for `bar3D`, `scatter3D`, `line3D`, `surface` |
| `geo3D` / `globe` *(ECharts-GL)* | Extruded 3D GeoJSON maps (`map3D`) and 3D Earth sphere with atmosphere halo, graticule, continents, `lines3D` flight arcs, `scatter3D` pins, and `bar3D` spikes |

## 3. Supported Components

| Component | Description |
|---|---|
| `title` | `text`, `subtext`, `left`/`top`, `textStyle`, and `{style\|text}` `rich` spans |
| `legend` | Interactive visibility toggling (`orient`, vertical/bottom grid avoidance, `type: "scroll"` pagination, `formatter`, `icon` incl. `path://`, `selectedMode: "single"\|"multiple"\|false`) |
| `tooltip` | `trigger: "item"` and `trigger: "axis"` (including grid whitespace hover snapping), multi-line `<br/>` / `\n` `formatter` (`{a}/{b}/{c}/{d}`, `{a0}/{c0}`), and drop shadows |
| `axisPointer` | `line`, `cross`, and `shadow` indicators with axis value pills |
| `visualMap` | `continuous` (`calculable` interactive range handle drag, `outOfRange`, `seriesIndex[]`) and `piecewise` (interactive click-to-filter pieces) |
| `dataZoom` | Horizontal & vertical `slider` (draggable handles & window) and `inside` (wheel zoom) |
| `dataset` | Object or 2D array `source`, `sourceHeader`, explicit `dimensions`, compound `transform` (`filter` with `and`/`or`/`not`, `sort`), `seriesLayoutBy: "row"\|"column"`, and `encode` |
| `markLine` / `markPoint` / `markArea` | `min`/`max`/`average`/`median`, numeric or category string `xAxis`/`yAxis`, `coord` pairs, custom `symbol`/`itemStyle`/labels (on `bar`, `line`, `scatter`, `candlestick`, `boxplot`) |
| `toolbox` | Interactive `magicType` (`line`/`bar`/`stack`), `dataView`, `dataZoom`, `restore`, and `saveAsImage` |
| `timeline` | `baseOption` + `options[]` frame switching, play/prev/next/node controls, and `autoPlay` |
| `media` | Responsive viewport media queries (`minWidth`/`maxWidth`/`minHeight`/`maxHeight`/`minAspectRatio`/`maxAspectRatio`) |
| `brush` | Interactive pointer drag-to-select + `dispatchAction({type: "brush", areas: [...]})` (`rect`/`polygon`/`lineX`/`lineY`) |
| `aria` / `decal` | `ECharts::ariaLabel()` accessible summary + `aria.decal` / `itemStyle.decal` pattern overlays |
| `thumbnail` *(ECharts 6.1.0)* | Minimap overview card with live datum dots and viewport frame |
| `graphic` | Recursive `group` + `rect`, `circle`, `ring`, `sector`, `arc`, `line`, `polyline`, `polygon`, `bezierCurve`, `path`, `text`, `image`, `$action: "remove"` |

## 4. Supported Series Types (23 / 23)

| `series[].type` | Description |
|---|---|
| `bar` | Vertical, horizontal, grouped, stacked, `realtimeSort` (Bar Race), polar (`roundCap`, `showBackground`), `barGap`/`barCategoryGap`/`barMinHeight`, `backgroundStyle`, `label.position`, `decal`, shadows |
| `line` | Cartesian & polar lines, `smooth`, `step: "start"\|"middle"\|"end"`, `sampling: "lttb"\|"average"\|"max"\|"min"`, `lineStyle.type` (`dashed`/`dotted`), `connectNulls`, `areaStyle` (`origin`), `endLabel` |
| `scatter` / `effectScatter` | Cartesian, polar, geo, singleAxis, calendar, and matrix scatter/bubble plots (`path://`, `image://`, built-in symbols) |
| `pie` | Pie, donut, half-donut (`startAngle`/`endAngle`), `borderRadius`, `padAngle`, `minAngle`, `roseType: "radius"\|"area"`, `avoidLabelOverlap`, `selectedMode`/`selectedOffset`, `calendar`/`matrix` placement, `rich` labels |
| `radar` | Multi-series radar polygons with area fills and interactive vertices |
| `boxplot` | Vertical & horizontal five-number summary `[min, q1, median, q3, max]` box-and-whisker plots |
| `candlestick` / `k` / `ohlc` | Vertical & horizontal (`layout: "horizontal"`) OHLC `[open, close, low, high]` & 5-tuple `[date, o, c, l, h]` financial K-line & Western OHLC tick-bar charts (`dataset` + `encode: {x, y:[1,2,3,4]}`, `hollow`, `large`, `color`/`color0`/`borderColor`/`borderColor0`/`borderColorDoji`, `barWidth`, `valueDim` markers, full OHLC tooltip, multi-grid K-line + MA + Volume + MACD synced via `dataZoom.xAxisIndex: [0,1]` & `axisPointer.link`) |
| `heatmap` | Cartesian, `calendar`, and `matrix` heatmaps (`itemStyle.borderRadius`/`borderWidth`, `label.formatter`) |
| `funnel` | Vertical & horizontal (`orient: "horizontal"`) trapezoids (`funnelAlign`, `sort`, `gap`) |
| `gauge` | Single & multi-pointer/multi-ring gauges (`progress.roundCap`/`overlap`, multi-zone `axisLine.lineStyle.color`, minor `axisTick`, `anchor`, `detail`) |
| `treemap` | Squarified hierarchical rectangles with interactive click drill-down and clickable multi-level `breadcrumb` |
| `sunburst` | Concentric radial hierarchical rings with `label.rotate` (`radial`/`tangential`), click drill-down, and center go-up button |
| `sankey` | Horizontal & vertical (`orient: "vertical"`) flow nodes and cubic Bezier ribbons (`source`/`target`/`gradient`) |
| `graph` | `force`, `circular` (`circular.rotateLabel`), or `none` directed/curved (`edgeSymbol`, `curveness`, `edgeLabel`, `categories`) diagrams with `roam` |
| `map` | Built-in real `"world"` (207 countries) & `"china"` (34 provinces, short/full alias matching) + standard & ECharts `UTF8Encoding` GeoJSON choropleth maps, ECharts equirectangular (`aspectScale: 0.75`) or `projection: "mercator"`, `emphasis.itemStyle.areaColor`, `label.formatter`, `properties.cp` centroids, polygon hit-testing, and `roam` |
| `tree` | Orthogonal (`LR`/`RL`/`TB`/`BT`) and `radial` trees with interactive click `expandAndCollapse` and `initialTreeDepth` |
| `lines` | Geo & cartesian curved (`curveness`) or `polyline` routes with `effect` markers |
| `parallel` | Multi-axis parallel coordinate polylines/curves |
| `pictorialBar` | Repeated/clipped/scaled custom symbols (`symbolRepeat`, `symbolClip`, `path://`) |
| `themeRiver` | Silhouette-centered stacked streamgraph ribbons on `singleAxis` |
| `chord` *(ECharts 6.1.0)* | Circular node sectors + quadratic Bezier flow ribbons (`source`/`target`/`gradient`) |
| `custom` | Built-in scientific shapes via `renderShape`: `errorbar`, `errorband`, `trail`, `tick`, `rule` |
| `bar3D` / `scatter3D` / `line3D` / `surface` / `voxel3D` (`heatmap3D`) / `lines3D` / `map3D` / `polygons3D` / `pie3D` / `graph3D` (`graphGL`) / `flowGL` *(ECharts-GL)* | Native 3D charts rendering identically across gCanvas, gUIkits, and SVG: `bar3D` (`stack`, `bevelSize`, `shape`: `box`/`cylinder`/`hex`/`cone`, `minHeight`, `label`, `dataset`+`encode: {x,y,z}`, radial 3D pillars on `globe`), `scatter3D` (`symbol`: `sphere`/`cube`/`octahedron`/`pyramid`, `dataset`+`encode`), `line3D` (`smooth` Catmull-Rom 3D splines + `areaStyle`/`ribbon` curtain), `surface` (`equation` & `parametricEquation` math parser/presets `torus`/`mobius`/`sphere`/`shell` + `wireframe` + `groundProjection`/`contour`), `voxel3D`/`heatmap3D` (4D `[x,y,z,intensity]` volumetric cubes + `threshold`/`voxelSize`/`opacity`), `pie3D` (extruded 3D pie/donut + `roseType`/variable heights + interactive click-explode `selectedMode`/`selectedOffset` + per-slice `legend` + leader labels), `map3D` (extruded GeoJSON + `label.show` + `emphasis.itemStyle.areaColor` + shadows), `polygons3D` (extruded 3D city/building blocks + `multiPolygon` + rooftop labels + shadows), `globe` (`environment: "starfield"`, `atmosphere: {show,color,offset}`, `landColor`), interactive `lines3D` (`effect` animated flight pulses + route hit-testing), `graph3D` (3D force/spherical), `flowGL` (RK2 vector field streamlines + animated flow particles), 3D `markPoint` (`max`/`min`/`average`/`coord`), `markLine` (`zAxis` threshold plane / 3D coord vector), & `markArea` (`zAxis` slab / `[coord0,coord1]` 3D volume box), `grid3D` `dataZoom` slicing, `xAxis3D`/`yAxis3D`/`zAxis3D` (`log`, `inverse`, `splitNumber`, `axisLabel.formatter`), `grid3D.splitArea` & `grid3D.axisPointer` 3D hover crosshairs, `light.main`/`shadow`, `viewControl` (`projection`, `preset`: `isometric`/`top`/`front`/`side`, `panX`/`panY`/`center`, `minAlpha`/`maxAlpha`/`minDistance`/`maxDistance`, `autoRotate`), `convertToPixel` for 3D/`globe`, 360° orbit drag, wheel zoom, and `view3D` action |

## 5. Built-in Themes & C++ API Highlights

Built-in themes: `"default"`, `"dark"`, `"v5"`, `"vintage"`, `"macarons"`, `"infographic"`, `"shine"`, `"roma"`, `"walden"`, `"westeros"`, `"essos"` (plus custom themes via `gChart::registerTheme(name, themeOption)`).

```cpp
#include <gChart/gChart.h>

gChart::Option option;
std::string error;
gChart::parse_option(json_text, option, error);

gChart::ECharts ec(800.0f, 600.0f, "macarons");
ec.setOption(option);
ec.appendData(0, gChart::Option::array({92, 108})); // streaming append

// Native backends
ec.paint(gcanvas_context);          // Direct native gCanvas (Vulkan/OpenGL/WebGPU)
ec.paint(guikits_render_commands);  // Direct gUIkits RenderCommandList
std::string svg = ec.toSvg();       // Standalone SVG export with gradients & drop shadows

// Coordinate conversion & multi-chart linking
auto px = ec.convertToPixel({{"seriesIndex", 0}}, {"Feb", 84});
auto data = ec.convertFromPixel({{"seriesIndex", 0}}, *px);
gChart::connect({&ec, &peerChart});

// Actions: legendToggleSelect, legendSelect, legendUnSelect, legendAllSelect, legendInverseSelect,
//          legendScroll, dataZoom, selectDataRange, timelineChange, timelinePlayChange, brush,
//          treemapRootToNode, sunburstRootToNode, treeExpandAndCollapse, pieSelect, pieUnSelect,
//          pieToggleSelect, highlight, downplay, showTip, hideTip, magicType, restore, select, unselect
ec.dispatchAction({{"type", "highlight"}, {"seriesIndex", 0}, {"dataIndex", 1}});
```
