#include "chart/3d/charts_3d_internal.h"

namespace gChart::chart {

using namespace detail3d;

void render3DScene(RenderContext& ctx) {
    if (auto globe = ctx.ecModel.getComponent("globe", 0)) {
        renderGlobeScene(ctx, globe);
    }
    bool hasGeo3D = ctx.ecModel.getComponent("geo3D", 0) != nullptr;
    bool hasGraph3D = false;
    bool hasFlowGL = false;
    bool hasPolygons3D = false;
    bool hasPie3D = false;
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        if (s->subType() == "map3D") hasGeo3D = true;
        if (s->subType() == "graph3D" || s->subType() == "graphGL") hasGraph3D = true;
        if (s->subType() == "flowGL") hasFlowGL = true;
        if (s->subType() == "polygons3D") hasPolygons3D = true;
        if (s->subType() == "pie3D") hasPie3D = true;
    }
    if (hasGeo3D) {
        renderGeo3DScene(ctx);
    }
    if (hasPolygons3D) {
        renderPolygons3DScene(ctx);
    }
    if (hasPie3D) {
        renderPie3DScene(ctx);
    }
    if (hasGraph3D) {
        renderGraph3DScene(ctx);
    }
    if (hasFlowGL) {
        renderFlowGLScene(ctx);
    }
    renderCartesian3DScene(ctx);
}

std::optional<zr::Vec2> convertToPixel3D(const GlobalModel& ecModel, float width, float height,
                                         const Option& finder, const Option& value) {
    if (!value.is_array() || value.size() < 2) return std::nullopt;
    const auto& v3 = ecModel.view3DState();

    bool isGlobe = finder.contains("globeIndex");
    if (!isGlobe && finder.contains("seriesIndex")) {
        if (auto s = ecModel.getSeriesByIndex(finder.value("seriesIndex", 0))) {
            isGlobe = (s->coordinateSystem() == "globe");
        }
    }
    if (isGlobe) {
        auto lon = util::tryToNumber(value[0]);
        auto lat = util::tryToNumber(value[1]);
        if (!lon || !lat) return std::nullopt;
        const Camera3D cam(width, height, v3.alpha, v3.beta, v3.distance, 0.0f,
                           v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
        const float r = 1.02f * 1.02f;
        return cam.project(lonLatToSphere(*lon, *lat, r));
    }

    if (value.size() < 3) return std::nullopt;
    auto initAx = [&](const std::string& mainType, std::size_t dimIdx) -> Axis3DInfo {
        Axis3DInfo info;
        auto comp = ecModel.getComponent(mainType, 0);
        if (comp) {
            info.isLog = (comp->getString("type", "", true) == "log");
            info.logBase = (std::max)(1.1, comp->getNumber("logBase", 10.0, true));
            info.inverse = comp->getBool("inverse", false, true);
            if (const auto* d = comp->getRaw("data", true); d && d->is_array() && !d->empty()) {
                info.isCategory = true;
                for (const auto& el : *d) {
                    if (el.is_string()) info.categories.push_back(el.get<std::string>());
                    else if (el.is_number_integer()) info.categories.push_back(std::to_string(el.get<long long>()));
                    else if (el.is_number()) info.categories.push_back(util::formatNumber(el.get<double>(), 1));
                }
            }
        }
        if (!info.isCategory) {
            double lo = 1e300, hi = -1e300;
            for (const auto& s : ecModel.series()) {
                if (!s->visible) continue;
                for (const auto& it : s->data().items()) {
                    if (it.filteredOut || it.values.size() <= dimIdx) continue;
                    const double v = it.values[dimIdx];
                    if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                        lo = (std::min)(lo, v); hi = (std::max)(hi, v);
                    }
                }
            }
            if (lo > hi) { lo = info.isLog ? 1.0 : 0.0; hi = 100.0; }
            if (dimIdx == 2 && !info.isLog) {
                for (const auto& s : ecModel.series()) {
                    if (s->visible && s->subType() == "bar3D") { lo = (std::min)(lo, 0.0); break; }
                }
            }
            if (comp) {
                if (const auto* mn = comp->getRaw("min", true); mn && mn->is_number()) lo = mn->get<double>();
                if (const auto* mx = comp->getRaw("max", true); mx && mx->is_number()) hi = mx->get<double>();
            }
            if (info.isLog) { lo = (std::max)(1e-6, lo); if (hi <= lo) hi = lo * info.logBase; }
            else if (hi <= lo) hi = lo + 1.0;
            info.minVal = lo; info.maxVal = hi;
        }
        return info;
    };

    const Axis3DInfo axX = initAx("xAxis3D", 0);
    const Axis3DInfo axY = initAx("yAxis3D", 1);
    const Axis3DInfo axZ = initAx("zAxis3D", 2);
    const auto grid3d = ecModel.getComponent("grid3D", 0);
    const float boxW = grid3d ? std::clamp(grid3d->getFloat("boxWidth", 100.0f, true) / 52.0f, 1.0f, 2.8f) : 1.92f;
    const float boxD = grid3d ? std::clamp(grid3d->getFloat("boxDepth", 80.0f, true) / 52.0f, 0.8f, 2.4f) : 1.54f;
    const float boxH = grid3d ? std::clamp(grid3d->getFloat("boxHeight", 68.0f, true) / 52.0f, 0.7f, 2.0f) : 1.28f;
    const Camera3D cam(width, height, v3.alpha, v3.beta, v3.distance, boxH * 0.42f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);

    const double vx = axX.resolveCoord(value[0], 0);
    const double vy = axY.resolveCoord(value[1], 0);
    const double vz = axZ.resolveCoord(value[2], 0);
    const bool onBand = axX.isCategory || axY.isCategory;
    const Vec3 wp{
        -boxW * 0.5f + axX.normalize(vx, onBand) * boxW,
        axZ.normalize(vz, false) * boxH,
        -boxD * 0.5f + axY.normalize(vy, onBand) * boxD
    };
    return cam.project(wp);
}

} // namespace gChart::chart
