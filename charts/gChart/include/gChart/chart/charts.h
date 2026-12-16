#pragma once

#include "gChart/view/view.h"

namespace gChart::chart {

// Shared helper to apply hover/selection emphasis/select states to a datum Displayable
void applyDatumInteractionState(zr::Displayable& el,
                                const RenderContext& ctx,
                                const std::string& itemId,
                                const std::string& seriesName,
                                const zr::Color& baseColor);

// Dispatches rendering for any supported ECharts series type
void renderSeries(const SeriesModel& seriesModel, RenderContext& ctx);

// Individual chart renderers
void renderBar(const SeriesModel& seriesModel, RenderContext& ctx);
void renderLine(const SeriesModel& seriesModel, RenderContext& ctx);
void renderScatter(const SeriesModel& seriesModel, RenderContext& ctx, bool isEffect);
void renderPie(const SeriesModel& seriesModel, RenderContext& ctx);
void renderRadar(const SeriesModel& seriesModel, RenderContext& ctx);
void renderBoxplot(const SeriesModel& seriesModel, RenderContext& ctx);
void renderCandlestick(const SeriesModel& seriesModel, RenderContext& ctx);
void renderHeatmap(const SeriesModel& seriesModel, RenderContext& ctx);
void renderFunnel(const SeriesModel& seriesModel, RenderContext& ctx);
void renderGauge(const SeriesModel& seriesModel, RenderContext& ctx);
void renderTreemap(const SeriesModel& seriesModel, RenderContext& ctx);
void renderSunburst(const SeriesModel& seriesModel, RenderContext& ctx);
void renderSankey(const SeriesModel& seriesModel, RenderContext& ctx);
void renderGraph(const SeriesModel& seriesModel, RenderContext& ctx);
void renderMap(const SeriesModel& seriesModel, RenderContext& ctx);
void renderCustom(const SeriesModel& seriesModel, RenderContext& ctx);
void renderTree(const SeriesModel& seriesModel, RenderContext& ctx);
void renderLines(const SeriesModel& seriesModel, RenderContext& ctx);
void renderParallel(const SeriesModel& seriesModel, RenderContext& ctx);
void renderPictorialBar(const SeriesModel& seriesModel, RenderContext& ctx);
void renderThemeRiver(const SeriesModel& seriesModel, RenderContext& ctx);
void renderChord(const SeriesModel& seriesModel, RenderContext& ctx);

// Native ECharts-GL 3D scene renderer (grid3D/geo3D/globe + bar3D/scatter3D/line3D/surface/lines3D/map3D/polygons3D/graph3D/flowGL)
void render3DScene(RenderContext& ctx);
std::optional<zr::Vec2> convertToPixel3D(const GlobalModel& ecModel, float width, float height,
                                         const Option& finder, const Option& value);

} // namespace gChart::chart
