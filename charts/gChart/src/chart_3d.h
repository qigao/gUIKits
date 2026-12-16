#pragma once

#include "gChart/model/global.h"
#include "gChart/zrender/types.h"

#include <gUIkits/event.h>
#include <gUIkits/render_command.h>

#include <optional>
#include <string>
#include <vector>

namespace gChart {

struct HitRegion3D {
    std::vector<zr::Vec2> polygon;
    std::string id;
    std::string series;
    double value = 0.0;
};

struct Chart3DRenderOptions {
    float yaw_deg = -30.0f;
    float pitch_deg = 24.0f;
    const std::string* selected_id = nullptr;
    const std::string* selected_series = nullptr;
    const gUIkits::UiActivatedItem* hovered = nullptr;
};

void render_chart_3d(const GlobalModel& ecModel,
                     float width,
                     float height,
                     const Chart3DRenderOptions& view3d,
                     gUIkits::RenderCommandList& commands,
                     std::vector<HitRegion3D>& out_hits);

std::optional<gUIkits::UiActivatedItem> hit_test_chart_3d(
    const std::vector<HitRegion3D>& hits,
    float local_x,
    float local_y);

} // namespace gChart
