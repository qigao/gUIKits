#pragma once

#include "gChart/view/view.h"

namespace gChart::component {

// Collect legend entries from ecModel (always populates ctx.legendItems even if showLegend=false)
void collectLegendItems(RenderContext& ctx);

void renderTitle(RenderContext& ctx);
void renderLegend(RenderContext& ctx);
void renderGridAndAxes(RenderContext& ctx);
void renderPolarAxes(RenderContext& ctx);
void renderRadarCoord(RenderContext& ctx);
void renderGeoBase(RenderContext& ctx);
void renderSingleAxes(RenderContext& ctx);
void renderParallelAxes(RenderContext& ctx);
void renderCalendars(RenderContext& ctx);
void renderMatrices(RenderContext& ctx);
void renderAxisBreaks(RenderContext& ctx);
void renderAxisPointer(RenderContext& ctx);
void renderVisualMap(RenderContext& ctx);
void renderDataZoom(RenderContext& ctx);
void renderMarkers(RenderContext& ctx, const SeriesModel& seriesModel, const Cartesian2D& cart);
void renderGraphic(RenderContext& ctx);
void renderToolbox(RenderContext& ctx);
void renderTimeline(RenderContext& ctx, int currentIndex, bool isPlaying);
void renderBrush(RenderContext& ctx);
void renderThumbnail(RenderContext& ctx);
void renderDataViewOverlay(RenderContext& ctx);
void renderTooltip(RenderContext& ctx);

// Post-render labelLayout pass (hideOverlap / moveOverlap: shiftX / shiftY)
void applyLabelLayoutPass(RenderContext& ctx);

} // namespace gChart::component
