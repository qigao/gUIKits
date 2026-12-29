# Charts source guide

[module.json](module.json) registers the chart engines, shared UI and layout
tests. The desktop SDK exposes the `gCharts` target. Include `<gChart/gChart.h>`
for the chart API and `<gChart/markdown_chart.h>` for Markdown integration.

## Chart animation

Use `<chart motion="progress">` to share a Motion timeline with other widgets.
Set `motion-progress: 1` as the resting style and animate it from 0 to 1.
Toad can update the chart command and the group's `data-motion-run` binding
together when new data arrives. Keep that binding unchanged for incremental
appends. See the [Motion example](../gUIkits/docs/MOTION_DESIGN.md#让-gchart-和说明文字同步播放)
and [chart gallery](../gUIkits/examples/chart_gallery/).

## Regional maps

Use the existing [map registry](gChart/include/gChart/util/geo_json.h)
for the built-in `world` and `china` maps or a host-registered map.
For regional totals, gCharts accepts a region name and a scalar value
in a `scatter` or `effectScatter` series on `geo`.

```json
{
  "geo": {"map":"world","center":"Singapore","roam":true},
  "series": [{
    "type":"effectScatter","coordinateSystem":"geo",
    "label":{"show":true},"labelLayout":{"hideOverlap":true},
    "data":[{"name":"Singapore","value":46},{"name":"Japan","value":132}]
  }]
}
```

The marker and a named `geo.center` use the region's projected centroid.
Exact names take priority over the existing Chinese province aliases.
Unknown names produce no marker. For a measured location, supply
`[longitude, latitude, value]`. An explicit coordinate pair takes priority
over the item's name. `labelLayout.hideOverlap` tries four positions for
plain geographic labels and hides a label if none fit.

To reuse a two-column table, set `dataset.source` to rows such as
`[["Singapore",46],["Japan",132]]` and omit `series.data`. For object rows
with different field names, use `encode: {itemName:"region",value:"p95"}`.
For typed streams, pass a single column of measurements and the region
names in `TypedSeriesData::labels`. A missing or unknown region is skipped.

Use `convertToPixel` with a `geoIndex` or geographic `seriesIndex` finder
and a name or coordinate pair. `convertFromPixel` returns longitude and
latitude in degrees for the same view. Both use the current projection,
zoom, pan and viewport size. The [OpenUI example](../openui/docs/agent_streaming_ui/openui_gallery.md#区域延迟地图)
streams the same readings to a map and a table.

## Where to make a change

| Area | Implementation | Tests |
| --- | --- | --- |
| Chart models, series and drawing | [gChart/src](gChart/src/), including [3D charts](gChart/src/chart/3d/) | [gChart/tests](gChart/tests/) |
| Chart data service, gUIkits, Markdown and Infographic adapters | [gChart/src/integration](gChart/src/integration/) | [gUIkits chart tests](../gUIkits/tests/charts/) |
| Diagram previews and Mermaid adapters | [gChart/src/diagrams](gChart/src/diagrams/) | [Chart gallery](../gUIkits/examples/chart_gallery/) |
| DOT parsing, layout, rendering and UI | [dotgraph/src](dotgraph/src/) | [DOT tests](dotgraph/tests/) |
| Mermaid parsers and flowchart rendering | [Mermaid guide](mermaid/README.md) and [module list](mermaid/module.json) | Each diagram's `tests/` and [golden fixtures](mermaid/golden/) |
| Graph placement shared by DOT and Mermaid flowcharts | [common/compound_placement.h](common/compound_placement.h) | [Layout adapters](tests/layout/) |
| Infographic parsing, scene representation and layout | [Infographic design](infographic/DESIGN.md) and [source](infographic/src/) | [Infographic tests](infographic/tests/) |
| Chart frames, graphs and plots | [ui/src/frames](ui/src/frames/), [ui/src/graph](ui/src/graph/) and [ui/src/plot](ui/src/plot/) | [Chart UI tests](ui/tests/) |

## Source boundaries

- DOT and Mermaid flowcharts use the same four source folders. `parser/`
  holds the Lemon grammar, re2c lexer and C wrapper. `layout/` places nodes
  and routes edges. `renderer/` produces drawing output. `ui/` creates gUIkits
  elements. Generated parsers live in the build directory.
- DOT accepts chains of directed or undirected edges. For example,
  `A -> B -> C [color=blue]` colors both edges. Each endpoint retains
  its port and compass point. A chain can duplicate up to 1 MiB of
  attribute text across its extra edges.
- Infographic keeps layout calculations in [src/layout](infographic/src/layout/).
  [Layout renderers](infographic/src/renderer/layouts/) build scenes and
  [emitters](infographic/src/renderer/emitters/) draw them to SVG, PlotScene
  or gCanvas. The [desktop chart adapter](gChart/src/integration/infographic_adapter.cpp)
  is compiled by `gCharts`.
- Chart frame XML lives in [ui/assets](ui/assets/). Its embedding templates
  live beside the frame implementations. Edit the XML and rebuild `chart_ui`.

## Verification

Run these from the repository root after [SDK setup](../README.md#build-with-slate).
The standalone layout project uses the restored gLayout SDK.

```sh
slate test --label charts
slate test --label flowchart
slate test --label parser
slate test --root .ci/glayout
```
