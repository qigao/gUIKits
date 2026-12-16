#include "chart_3d.h"

#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/geo_json.h"
#include "gChart/zrender/shapes.h"

#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>

namespace gChart {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 normalize3(Vec3 v) {
    const float len = std::sqrt(dot3(v, v));
    return len > 1e-6f ? Vec3{v.x / len, v.y / len, v.z / len} : Vec3{0.0f, 1.0f, 0.0f};
}

zr::Color shadeColor(zr::Color base, Vec3 normal, bool highlighted = false) {
    static const Vec3 kLight = normalize3({-0.42f, 0.82f, 0.56f});
    static const Vec3 kHalf = normalize3({-0.22f, 0.58f, 0.78f});
    const Vec3 n = normalize3(normal);
    const float ndotl = (std::max)(0.0f, dot3(n, kLight));
    const float spec = std::pow((std::max)(0.0f, dot3(n, kHalf)), 18.0f) * 0.16f;
    float factor = 0.54f + 0.48f * ndotl;
    if (highlighted) factor *= 1.15f;
    return zr::Color(
        std::clamp(base.r * factor + spec, 0.0f, 1.0f),
        std::clamp(base.g * factor + spec, 0.0f, 1.0f),
        std::clamp(base.b * factor + spec, 0.0f, 1.0f),
        base.a);
}

struct Camera3D {
    float cx = 0.0f, cy = 0.0f, focal = 360.0f, camDist = 3.85f, centerY = 0.36f;
    float sinYaw = 0.0f, cosYaw = 1.0f, sinPitch = 0.0f, cosPitch = 1.0f;

    Camera3D(float viewW, float viewH, float yawDeg, float pitchDeg, float yCenter = 0.36f)
        : cx(viewW * 0.5f), cy(viewH * 0.56f),
          focal((std::min)(viewW, viewH) * 1.32f), centerY(yCenter) {
        const float yaw = std::clamp(yawDeg, -85.0f, 85.0f) * kDegToRad;
        const float pitch = std::clamp(pitchDeg, 6.0f, 75.0f) * kDegToRad;
        sinYaw = std::sin(yaw); cosYaw = std::cos(yaw);
        sinPitch = std::sin(pitch); cosPitch = std::cos(pitch);
    }

    Vec3 toCam(Vec3 p) const {
        const float py = p.y - centerY;
        const float x1 = p.x * cosYaw + p.z * sinYaw;
        const float z1 = -p.x * sinYaw + p.z * cosYaw;
        const float y2 = py * cosPitch - z1 * sinPitch;
        const float z2 = py * sinPitch + z1 * cosPitch;
        return {x1, y2, z2};
    }

    zr::Vec2 project(Vec3 p, float* outDepth = nullptr) const {
        const Vec3 c = toCam(p);
        const float denom = (std::max)(0.45f, camDist - c.z);
        const float s = focal / denom;
        if (outDepth) *outDepth = c.z;
        return {cx + c.x * s, cy - c.y * s};
    }
};

struct DrawPoly3D {
    std::vector<zr::Vec2> pts;
    zr::Color fill{};
    zr::Color stroke{};
    float strokeW = 0.0f;
    float depth = 0.0f;
    int layer = 2;
    bool hasHit = false;
    std::string id;
    std::string series;
    double value = 0.0;
};

struct DrawLine3D {
    zr::Vec2 a, b;
    zr::Color color;
    float width = 1.0f;
    float depth = 0.0f;
    int layer = 1;
};

struct DrawLabel3D {
    std::string text;
    zr::Vec2 pos;
    zr::Color color;
    float size = 11.0f;
};

struct Scene3D {
    const Camera3D& cam;
    std::vector<DrawPoly3D> polys;
    std::vector<DrawLine3D> lines;
    std::vector<DrawLabel3D> labels;

    void addPoly(const std::vector<Vec3>& worldPts,
                 zr::Color fill, zr::Color stroke, float strokeW, int layer,
                 bool hasHit = false, std::string id = {}, std::string series = {}, double value = 0.0) {
        if (worldPts.size() < 3) return;
        DrawPoly3D dp;
        dp.pts.reserve(worldPts.size());
        float depthSum = 0.0f;
        for (const auto& wp : worldPts) {
            float d = 0.0f;
            dp.pts.push_back(cam.project(wp, &d));
            depthSum += d;
        }
        dp.fill = fill;
        dp.stroke = stroke;
        dp.strokeW = strokeW;
        dp.depth = depthSum / static_cast<float>(worldPts.size());
        dp.layer = layer;
        dp.hasHit = hasHit;
        dp.id = std::move(id);
        dp.series = std::move(series);
        dp.value = value;
        polys.push_back(std::move(dp));
    }

    void addLine(Vec3 a, Vec3 b, zr::Color col, float width = 1.0f, int layer = 1) {
        float da = 0.0f, db = 0.0f;
        lines.push_back({cam.project(a, &da), cam.project(b, &db), col, width, (da + db) * 0.5f, layer});
    }

    void addPrism(float x0, float x1, float y0, float y1, float z0, float z1,
                  zr::Color base, bool highlighted,
                  const std::string& id, const std::string& series, double value) {
        const zr::Color border = util::liftColor(base, -0.25f);
        // Top
        addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}},
                shadeColor(base, {0, 1, 0}, highlighted), border, 0.8f, 2, true, id, series, value);
        // Front (+z)
        addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}},
                shadeColor(base, {0, 0, 1}, highlighted), border, 0.8f, 2, true, id, series, value);
        // Back (-z)
        addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}},
                shadeColor(base, {0, 0, -1}, highlighted), border, 0.8f, 2, true, id, series, value);
        // Right (+x)
        addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}},
                shadeColor(base, {1, 0, 0}, highlighted), border, 0.8f, 2, true, id, series, value);
        // Left (-x)
        addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}},
                shadeColor(base, {-1, 0, 0}, highlighted), border, 0.8f, 2, true, id, series, value);
    }

    void flush(gUIkits::RenderCommandList& commands, std::vector<HitRegion3D>& outHits) {
        outHits.clear();
        std::stable_sort(polys.begin(), polys.end(), [](const DrawPoly3D& a, const DrawPoly3D& b) {
            if (a.layer != b.layer) return a.layer < b.layer;
            return a.depth < b.depth; // painter's algorithm: far to near
        });
        std::stable_sort(lines.begin(), lines.end(), [](const DrawLine3D& a, const DrawLine3D& b) {
            if (a.layer != b.layer) return a.layer < b.layer;
            return a.depth < b.depth;
        });

        // Floor/grid lines first (layer <= 1)
        for (const auto& p : polys) {
            if (p.layer > 1) continue;
            emitPoly(p, commands, outHits);
        }
        for (const auto& l : lines) {
            commands.draw_line(l.a.x, l.a.y, l.b.x, l.b.y, zr::Paint::solid(l.color), l.width);
        }
        // Marks (layer >= 2)
        for (const auto& p : polys) {
            if (p.layer <= 1) continue;
            emitPoly(p, commands, outHits);
        }
        for (const auto& lbl : labels) {
            commands.draw_text(lbl.text, lbl.pos.x, lbl.pos.y, "sans-serif", lbl.size, false, lbl.color);
        }
    }

    static void emitPoly(const DrawPoly3D& p, gUIkits::RenderCommandList& commands,
                         std::vector<HitRegion3D>& outHits) {
        if (p.pts.size() < 3) return;
        for (const auto& pt : p.pts) {
            if (!std::isfinite(pt.x) || !std::isfinite(pt.y)) return;
        }
        std::string d;
        char seg[64];
        for (std::size_t i = 0; i < p.pts.size(); ++i) {
            stun::graphics::format_svg_path(seg, sizeof(seg), i == 0 ? "M %.2f %.2f" : " L %.2f %.2f",
                                            p.pts[i].x, p.pts[i].y);
            d += seg;
        }
        d += " Z";
        commands.fill_path(d, zr::Paint::solid(p.fill));
        if (p.strokeW > 0.0f && p.stroke.a > 0.0f) {
            commands.stroke_path(d, zr::Paint::solid(p.stroke), p.strokeW);
        }
        if (p.hasHit) {
            outHits.push_back({p.pts, p.id, p.series, p.value});
        }
    }
};

void addStageFloor(Scene3D& scene, const zr::Color& axisCol, double maxTickVal = 0.0,
                   const zr::Color& labelCol = zr::Color(0.45f, 0.48f, 0.54f, 1.0f)) {
    const zr::Color floorFill = util::withAlpha(axisCol, 0.08f);
    const zr::Color floorStroke = util::withAlpha(axisCol, 0.28f);
    // Floor + Back + Left stage walls
    scene.addPoly({{-1.15f, 0.0f, -0.75f}, {1.15f, 0.0f, -0.75f},
                   {1.15f, 0.0f, 0.75f}, {-1.15f, 0.0f, 0.75f}},
                  floorFill, floorStroke, 1.0f, 0);
    scene.addPoly({{-1.15f, 0.0f, -0.75f}, {1.15f, 0.0f, -0.75f},
                   {1.15f, 1.0f, -0.75f}, {-1.15f, 1.0f, -0.75f}},
                  util::withAlpha(axisCol, 0.03f), util::withAlpha(axisCol, 0.22f), 0.8f, 0);
    scene.addPoly({{-1.15f, 0.0f, -0.75f}, {-1.15f, 0.0f, 0.75f},
                   {-1.15f, 1.0f, 0.75f}, {-1.15f, 1.0f, -0.75f}},
                  util::withAlpha(axisCol, 0.04f), util::withAlpha(axisCol, 0.22f), 0.8f, 0);
    for (int i = 0; i <= 4; ++i) {
        const float y = static_cast<float>(i) * 0.25f;
        scene.addLine({-1.15f, y, -0.75f}, {1.15f, y, -0.75f}, util::withAlpha(axisCol, 0.22f), 0.9f, 1);
        scene.addLine({-1.15f, y, -0.75f}, {-1.15f, y, 0.75f}, util::withAlpha(axisCol, 0.20f), 0.9f, 1);
        if (maxTickVal > 0.0) {
            const auto lp = scene.cam.project({-1.26f, y, 0.75f});
            scene.labels.push_back({util::formatNumber(maxTickVal * static_cast<double>(i) * 0.25, 0),
                                    {lp.x - 16.0f, lp.y - 5.0f}, labelCol, 9.5f});
        }
    }
}

bool isHighlighted(const Chart3DRenderOptions& view3d, const std::string& id, const std::string& series) {
    if (view3d.selected_id && !view3d.selected_id->empty() && *view3d.selected_id == id &&
        (!view3d.selected_series || view3d.selected_series->empty() || *view3d.selected_series == series)) {
        return true;
    }
    if (view3d.hovered && view3d.hovered->id == id &&
        (view3d.hovered->series.empty() || view3d.hovered->series == series)) {
        return true;
    }
    return false;
}

} // namespace

void render_chart_3d(const GlobalModel& ecModel,
                     float width,
                     float height,
                     const Chart3DRenderOptions& view3d,
                     gUIkits::RenderCommandList& commands,
                     std::vector<HitRegion3D>& out_hits) {
    out_hits.clear();
    if (width <= 0.0f || height <= 0.0f || ecModel.series().empty()) return;

    const auto& firstSeries = *ecModel.series().front();
    const std::string primaryType = firstSeries.subType();
    const Camera3D cam(width, height, view3d.yaw_deg, view3d.pitch_deg,
                       primaryType == "pie" || primaryType == "map" ? 0.12f : 0.36f);
    Scene3D scene{cam, {}, {}, {}};

    const zr::Color axisCol = ecModel.axisLineColor();

    if (primaryType == "pie") {
        double total = 0.0;
        for (const auto& it : firstSeries.data().items()) {
            if (!it.filteredOut && it.primaryValue() > 0.0) total += it.primaryValue();
        }
        if (total > 0.0) {
            float angle = -kPi * 0.5f;
            const float rOut = 0.92f;
            const float rIn = firstSeries.has("radius", true) && firstSeries.getRaw("radius", true)->is_array() ? 0.42f : 0.0f;
            const float thick = 0.22f;
            for (std::size_t i = 0; i < firstSeries.data().count(); ++i) {
                const auto& it = firstSeries.data().item(i);
                if (it.filteredOut || it.primaryValue() <= 0.0) continue;
                const float span = static_cast<float>(it.primaryValue() / total) * 2.0f * kPi;
                const zr::Color col = it.visualColor.value_or(ecModel.getPaletteColor(i));
                const bool hi = isHighlighted(view3d, it.id, it.name);
                const int segs = (std::max)(4, static_cast<int>(std::ceil(span / 0.25f)));
                std::vector<Vec3> topRing;
                for (int s = 0; s <= segs; ++s) {
                    const float a = angle + span * static_cast<float>(s) / static_cast<float>(segs);
                    topRing.push_back({rOut * std::cos(a), thick, rOut * std::sin(a)});
                }
                if (rIn > 0.01f) {
                    for (int s = segs; s >= 0; --s) {
                        const float a = angle + span * static_cast<float>(s) / static_cast<float>(segs);
                        topRing.push_back({rIn * std::cos(a), thick, rIn * std::sin(a)});
                    }
                } else {
                    topRing.push_back({0.0f, thick, 0.0f});
                }
                // Side outer wall segments
                for (int s = 0; s < segs; ++s) {
                    const float a0 = angle + span * static_cast<float>(s) / static_cast<float>(segs);
                    const float a1 = angle + span * static_cast<float>(s + 1) / static_cast<float>(segs);
                    const float am = (a0 + a1) * 0.5f;
                    scene.addPoly(
                        {{rOut * std::cos(a0), 0.0f, rOut * std::sin(a0)},
                         {rOut * std::cos(a1), 0.0f, rOut * std::sin(a1)},
                         {rOut * std::cos(a1), thick, rOut * std::sin(a1)},
                         {rOut * std::cos(a0), thick, rOut * std::sin(a0)}},
                        shadeColor(col, {std::cos(am), 0.0f, std::sin(am)}, hi),
                        util::liftColor(col, -0.2f), 0.6f, 2, true, it.id, it.name, it.primaryValue());
                }
                scene.addPoly(topRing, shadeColor(col, {0, 1, 0}, hi),
                              util::liftColor(col, -0.2f), 0.8f, 2, true, it.id, it.name, it.primaryValue());
                angle += span;
            }
        }
    } else if (primaryType == "map") {
        // Extrude GeoJSON polygons on Y-up 3D floor (matching 2D equirectangular projection & back-face culled walls)
        util::GeoMapData mapData;
        util::GeoMapData inlineItems;
        for (const auto& it : firstSeries.data().items()) {
            if (it.rawItem.is_object() && it.rawItem.contains("geometry")) {
                auto parsed = util::parseGeoJson(it.rawItem["geometry"], it.name);
                for (auto& r : parsed.regions) {
                    if (r.name.empty()) r.name = it.name;
                    inlineItems.regions.push_back(std::move(r));
                }
            }
        }
        if (const auto* inlineGeo = firstSeries.getRaw("geoJson", true)) {
            mapData = util::parseGeoJson(*inlineGeo, "map");
        } else if (!inlineItems.regions.empty()) {
            mapData = std::move(inlineItems);
        } else if (const auto* reg = util::getRegisteredMap(firstSeries.getString("map", "", true))) {
            mapData = *reg;
        }
        const float aspectScale = std::clamp(firstSeries.getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f);
        const bool useMercator = firstSeries.getString("projection", "", true) == "mercator";
        auto projGeo = [&](double lon, double lat) -> zr::Vec2 {
            return useMercator ? util::projectMercator(lon, lat)
                               : util::projectEquirectangular(lon, lat, aspectScale);
        };
        float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
        for (const auto& r : mapData.regions) {
            for (const auto& poly : r.polygons) {
                for (const auto& pt : poly) {
                    const auto m = projGeo(pt.x, pt.y);
                    minX = (std::min)(minX, m.x); maxX = (std::max)(maxX, m.x);
                    minZ = (std::min)(minZ, m.y); maxZ = (std::max)(maxZ, m.y);
                }
            }
        }
        double maxV = 1.0;
        for (const auto& it : firstSeries.data().items()) maxV = (std::max)(maxV, std::abs(it.primaryValue()));
        const float spanX = (std::max)(1e-4f, maxX - minX);
        const float spanZ = (std::max)(1e-4f, maxZ - minZ);
        const float mapScale = (std::min)(2.15f / spanX, 1.45f / spanZ);
        const Vec3 viewDir = normalize3({-cam.cosPitch * cam.sinYaw, cam.sinPitch, cam.cosPitch * cam.cosYaw});

        for (std::size_t ri = 0; ri < mapData.regions.size(); ++ri) {
            const auto& r = mapData.regions[ri];
            double val = 50.0;
            std::string id = r.name;
            zr::Color col = ecModel.getPaletteColor(ri);
            for (const auto& it : firstSeries.data().items()) {
                if (util::matchGeoRegionName(r.name, it.name)) {
                    val = it.primaryValue();
                    id = it.id;
                    if (it.visualColor) col = *it.visualColor;
                    break;
                }
            }
            const float h = 0.08f + static_cast<float>(std::clamp(std::abs(val) / maxV, 0.0, 1.0)) * 0.34f;
            const bool hi = isHighlighted(view3d, id, r.name);
            for (const auto& poly : r.polygons) {
                std::vector<Vec3> topPts;
                topPts.reserve(poly.size());
                for (const auto& pt : poly) {
                    const auto m = projGeo(pt.x, pt.y);
                    const float wx = (m.x - (minX + maxX) * 0.5f) * mapScale;
                    const float wz = (m.y - (minZ + maxZ) * 0.5f) * mapScale;
                    if (topPts.empty() || std::hypot(wx - topPts.back().x, wz - topPts.back().z) > 1e-4f) {
                        topPts.push_back({wx, h, wz});
                    }
                }
                if (topPts.size() >= 2 && std::hypot(topPts.front().x - topPts.back().x, topPts.front().z - topPts.back().z) < 1e-4f) {
                    topPts.pop_back();
                }
                if (topPts.size() < 3) continue;
                float area2 = 0.0f;
                for (std::size_t k = 0; k < topPts.size(); ++k) {
                    const auto& a = topPts[k];
                    const auto& b = topPts[(k + 1) % topPts.size()];
                    area2 += a.x * b.z - b.x * a.z;
                }
                const float windSign = area2 >= 0.0f ? 1.0f : -1.0f;
                const std::size_t rn = topPts.size();
                for (std::size_t k = 0; k < rn; ++k) {
                    const Vec3& a = topPts[k];
                    const Vec3& b = topPts[(k + 1) % rn];
                    const Vec3 e = b - a;
                    const Vec3 n = normalize3({e.z * windSign, 0.0f, -e.x * windSign});
                    if (dot3(n, viewDir) <= 0.0f) continue;
                    scene.addPoly(
                        {{a.x, 0.0f, a.z}, {b.x, 0.0f, b.z}, b, a},
                        shadeColor(col, n, hi), util::liftColor(col, -0.25f), 0.4f, 2,
                        true, id, r.name, val);
                }
                scene.addPoly(topPts, shadeColor(col, {0, 1, 0}, hi),
                              util::liftColor(col, -0.2f), 0.65f, 3, true, id, r.name, val);
            }
        }
    } else if (primaryType == "heatmap") {
        addStageFloor(scene, axisCol);
        std::vector<std::string> xKeys, yKeys;
        auto keyIdx = [](std::vector<std::string>& keys, const std::string& s) -> double {
            for (std::size_t k = 0; k < keys.size(); ++k) {
                if (keys[k] == s) return static_cast<double>(k);
            }
            keys.push_back(s);
            return static_cast<double>(keys.size() - 1);
        };
        struct HmCell { double x = 0.0, y = 0.0, v = 0.0; std::size_t idx = 0; };
        std::vector<HmCell> cells;
        double maxV = 1.0, maxX = 1.0, maxY = 1.0;
        for (std::size_t i = 0; i < firstSeries.data().count(); ++i) {
            const auto& it = firstSeries.data().item(i);
            if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
            const double xv = std::isfinite(it.values[0])
                ? it.values[0]
                : keyIdx(xKeys, it.dimString(0).empty() ? std::to_string(i) : it.dimString(0));
            const double yv = std::isfinite(it.values[1])
                ? it.values[1]
                : keyIdx(yKeys, it.dimString(1).empty() ? std::to_string(0) : it.dimString(1));
            const double vv = it.values[2];
            maxX = (std::max)(maxX, xv);
            maxY = (std::max)(maxY, yv);
            maxV = (std::max)(maxV, std::abs(vv));
            cells.push_back({xv, yv, vv, i});
        }
        const float dx = 1.8f / static_cast<float>(maxX + 1.0);
        const float dz = 1.1f / static_cast<float>(maxY + 1.0);
        for (const auto& cell : cells) {
            const auto& it = firstSeries.data().item(cell.idx);
            const float cx = -0.9f + (static_cast<float>(cell.x) + 0.5f) * dx;
            const float cz = -0.55f + (static_cast<float>(cell.y) + 0.5f) * dz;
            const float h = (std::max)(0.04f, static_cast<float>(std::abs(cell.v) / maxV) * 0.9f);
            const zr::Color col = it.visualColor.value_or(ecModel.getPaletteColor(0));
            const bool hi = isHighlighted(view3d, it.id, firstSeries.name());
            scene.addPrism(cx - dx * 0.36f, cx + dx * 0.36f, 0.0f, h,
                           cz - dz * 0.36f, cz + dz * 0.36f, col, hi,
                           it.id, firstSeries.name(), cell.v);
        }
    } else if (primaryType == "line") {
        // 3D Extruded Ribbon Walls + Ridge Lines for 2D line series in 3D Orbit mode
        double maxV = 1.0;
        std::size_t maxCount = 2;
        for (const auto& s : ecModel.series()) {
            if (!s->visible) continue;
            maxCount = (std::max)(maxCount, s->data().count());
            for (const auto& it : s->data().items()) {
                const double v = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                if (std::isfinite(v)) maxV = (std::max)(maxV, std::abs(v));
            }
        }
        addStageFloor(scene, axisCol, maxV, ecModel.axisLabelColor());
        const std::size_t sCount = (std::max)(std::size_t{1}, ecModel.series().size());
        const float stepZ = 1.0f / static_cast<float>(sCount);
        const float ribbonThick = (std::min)(0.09f, stepZ * 0.28f);

        for (std::size_t si = 0; si < ecModel.series().size(); ++si) {
            const auto& s = *ecModel.series()[si];
            if (!s.visible) continue;
            const float cz = -0.5f + (static_cast<float>(si) + 0.5f) * stepZ;
            const std::string sName = s.has("name", true) ? s.name() : std::string{};
            const zr::Color baseCol = s.data().seriesColor;
            std::vector<Vec3> ridge;
            for (std::size_t i = 0; i < s.data().count(); ++i) {
                const auto& it = s.data().item(i);
                if (it.filteredOut) continue;
                const double v = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                if (!std::isfinite(v)) continue;
                const float x = -0.95f + 1.9f * static_cast<float>(i) / static_cast<float>((std::max)(std::size_t{1}, maxCount - 1));
                const float y = (std::max)(0.03f, static_cast<float>(std::abs(v) / maxV) * 0.92f);
                const Vec3 cur{x, y, cz};
                const bool hi = isHighlighted(view3d, it.id, sName);
                if (!ridge.empty()) {
                    const Vec3 prev = ridge.back();
                    // Front ribbon face + top ridge bevel
                    scene.addPoly({{prev.x, 0.0f, cz + ribbonThick}, {cur.x, 0.0f, cz + ribbonThick},
                                   {cur.x, cur.y, cz + ribbonThick}, {prev.x, prev.y, cz + ribbonThick}},
                                  util::withAlpha(shadeColor(baseCol, {0, 0, 1}, hi), 0.78f),
                                  util::liftColor(baseCol, -0.2f), 0.7f, 2, true, it.id, sName, v);
                    scene.addPoly({{prev.x, prev.y, cz - ribbonThick}, {cur.x, cur.y, cz - ribbonThick},
                                   {cur.x, cur.y, cz + ribbonThick}, {prev.x, prev.y, cz + ribbonThick}},
                                  shadeColor(baseCol, {0, 1, 0}, hi),
                                  util::liftColor(baseCol, -0.25f), 0.7f, 2, true, it.id, sName, v);
                }
                // Vertex jewel marker
                scene.addPrism(x - 0.035f, x + 0.035f, y - 0.035f, y + 0.035f,
                               cz - ribbonThick, cz + ribbonThick, baseCol, hi, it.id, sName, v);
                ridge.push_back(cur);
            }
        }
    } else if (primaryType == "scatter" || primaryType == "effectScatter") {
        // 3D Octahedron Gems + Floor Drop-Stems for 2D scatter in 3D Orbit mode
        double minX = 1e30, maxX = -1e30, maxY = 1.0;
        for (const auto& s : ecModel.series()) {
            if (!s->visible) continue;
            for (const auto& it : s->data().items()) {
                if (it.values.size() >= 2 && std::isfinite(it.values[0]) && std::isfinite(it.values[1])) {
                    minX = (std::min)(minX, it.values[0]);
                    maxX = (std::max)(maxX, it.values[0]);
                    maxY = (std::max)(maxY, std::abs(it.values[1]));
                }
            }
        }
        if (minX >= maxX) { minX = 0.0; maxX = 1.0; }
        addStageFloor(scene, axisCol, maxY, ecModel.axisLabelColor());
        const std::size_t sCount = (std::max)(std::size_t{1}, ecModel.series().size());
        const float stepZ = 1.0f / static_cast<float>(sCount);
        for (std::size_t si = 0; si < ecModel.series().size(); ++si) {
            const auto& s = *ecModel.series()[si];
            if (!s.visible) continue;
            const float cz = -0.5f + (static_cast<float>(si) + 0.5f) * stepZ;
            const std::string sName = s.has("name", true) ? s.name() : std::string{};
            for (std::size_t i = 0; i < s.data().count(); ++i) {
                const auto& it = s.data().item(i);
                if (it.filteredOut || it.values.size() < 2) continue;
                const float x = -0.95f + 1.9f * static_cast<float>((it.values[0] - minX) / (maxX - minX));
                const float y = (std::max)(0.05f, static_cast<float>(std::abs(it.values[1]) / maxY) * 0.92f);
                const zr::Color col = it.visualColor.value_or(s.data().seriesColor);
                const bool hi = isHighlighted(view3d, it.id, sName);
                scene.addLine({x, 0.0f, cz}, {x, y, cz}, util::withAlpha(col, 0.35f), 0.9f, 1);
                const float r = 0.055f;
                scene.addPrism(x - r, x + r, y - r, y + r, cz - r, cz + r, col, hi, it.id, sName, it.values[1]);
            }
        }
    } else if (primaryType == "radar") {
        // 3D Extruded Radar Polygonal Prism
        addStageFloor(scene, axisCol);
        const auto radarComp = ecModel.getComponent("radar", 0);
        std::vector<double> maxes;
        std::vector<std::string> names;
        if (radarComp) {
            if (const auto* inds = radarComp->getRaw("indicator", true); inds && inds->is_array()) {
                for (const auto& ind : *inds) {
                    if (!ind.is_object()) continue;
                    names.push_back(ind.value("name", std::string{}));
                    maxes.push_back((std::max)(1.0, ind.value("max", 100.0)));
                }
            }
        }
        if (maxes.size() >= 3) {
            const std::size_t n = maxes.size();
            for (std::size_t k = 0; k < n; ++k) {
                const float a = -kPi * 0.5f - 2.0f * kPi * static_cast<float>(k) / static_cast<float>(n);
                scene.addLine({0, 0.01f, 0}, {0.9f * std::cos(a), 0.01f, 0.9f * std::sin(a)},
                              util::withAlpha(axisCol, 0.35f), 0.9f, 1);
            }
            for (std::size_t i = 0; i < firstSeries.data().count(); ++i) {
                const auto& it = firstSeries.data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const zr::Color col = it.visualColor.value_or(ecModel.getPaletteColor(i));
                const float h = 0.16f + static_cast<float>(i) * 0.14f;
                const bool hi = isHighlighted(view3d, it.id, it.name);
                std::vector<Vec3> topRing;
                for (std::size_t k = 0; k < n && k < it.values.size(); ++k) {
                    const float a = -kPi * 0.5f - 2.0f * kPi * static_cast<float>(k) / static_cast<float>(n);
                    const float r = 0.85f * static_cast<float>(std::clamp(it.values[k] / maxes[k], 0.0, 1.0));
                    topRing.push_back({r * std::cos(a), h, r * std::sin(a)});
                }
                for (std::size_t k = 0; k < topRing.size(); ++k) {
                    const auto& p0 = topRing[k];
                    const auto& p1 = topRing[(k + 1) % topRing.size()];
                    scene.addPoly({{p0.x, 0.0f, p0.z}, {p1.x, 0.0f, p1.z}, p1, p0},
                                  util::withAlpha(shadeColor(col, {p0.x + p1.x, 0, p0.z + p1.z}, hi), 0.72f),
                                  util::liftColor(col, -0.2f), 0.7f, 2, true, names[k], it.name, it.values[k]);
                }
                scene.addPoly(topRing, util::withAlpha(shadeColor(col, {0, 1, 0}, hi), 0.85f),
                              util::liftColor(col, -0.2f), 0.9f, 2, true, it.id, it.name, it.values[0]);
            }
        }
    } else if (primaryType == "funnel") {
        // 3D Stacked Frustum Pyramid Layers
        addStageFloor(scene, axisCol);
        struct FItem { std::size_t idx; double val; };
        std::vector<FItem> fItems;
        double maxV = 1.0;
        for (std::size_t i = 0; i < firstSeries.data().count(); ++i) {
            const auto& it = firstSeries.data().item(i);
            if (!it.filteredOut && it.primaryValue() > 0.0) {
                fItems.push_back({i, it.primaryValue()});
                maxV = (std::max)(maxV, it.primaryValue());
            }
        }
        std::stable_sort(fItems.begin(), fItems.end(), [](const FItem& a, const FItem& b) { return a.val > b.val; });
        const float layerH = fItems.empty() ? 0.2f : (0.95f / static_cast<float>(fItems.size()));
        for (std::size_t li = 0; li < fItems.size(); ++li) {
            const auto& it = firstSeries.data().item(fItems[li].idx);
            const float half = 0.18f + 0.65f * static_cast<float>(fItems[li].val / maxV);
            const float y0 = (static_cast<float>(fItems.size() - 1 - li)) * layerH;
            const float y1 = y0 + layerH * 0.86f;
            const zr::Color col = it.visualColor.value_or(ecModel.getPaletteColor(fItems[li].idx));
            const bool hi = isHighlighted(view3d, it.id, it.name);
            scene.addPrism(-half, half, y0, y1, -half * 0.65f, half * 0.65f, col, hi,
                           it.id, it.name, fItems[li].val);
        }
    } else {
        // Default 3D columns for bar, boxplot, candlestick, etc.
        double maxV = 1.0;
        std::size_t maxCount = 1;
        for (const auto& s : ecModel.series()) {
            if (!s->visible) continue;
            maxCount = (std::max)(maxCount, s->data().count());
            for (const auto& it : s->data().items()) {
                const double v = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                if (std::isfinite(v)) maxV = (std::max)(maxV, std::abs(v));
            }
        }
        addStageFloor(scene, axisCol, maxV, ecModel.axisLabelColor());
        const std::size_t sCount = (std::max)(std::size_t{1}, ecModel.series().size());
        const float stepX = 1.9f / static_cast<float>(maxCount);
        const float stepZ = 1.0f / static_cast<float>(sCount);
        const float halfW = (std::min)(0.14f, stepX * 0.32f);
        const float halfD = (std::min)(0.14f, stepZ * 0.32f);

        for (std::size_t si = 0; si < ecModel.series().size(); ++si) {
            const auto& s = *ecModel.series()[si];
            if (!s.visible) continue;
            const float cz = -0.5f + (static_cast<float>(si) + 0.5f) * stepZ;
            const std::string sName = s.has("name", true) ? s.name() : std::string{};
            for (std::size_t i = 0; i < s.data().count(); ++i) {
                const auto& it = s.data().item(i);
                if (it.filteredOut) continue;
                const double v = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                if (!std::isfinite(v)) continue;
                const float cx = -0.95f + (static_cast<float>(i) + 0.5f) * stepX;
                const float h = (std::max)(0.04f, static_cast<float>(std::abs(v) / maxV) * 0.95f);
                const zr::Color col = it.visualColor.value_or(s.data().seriesColor);
                const bool hi = isHighlighted(view3d, it.id, sName);
                scene.addPrism(cx - halfW, cx + halfW, 0.0f, h, cz - halfD, cz + halfD,
                               col, hi, it.id, sName, v);
                if (si == 0 && !it.name.empty()) {
                    const auto lp = cam.project({cx, 0.0f, 0.82f});
                    scene.labels.push_back({it.name, {lp.x - 10.0f, lp.y}, ecModel.axisLabelColor(), 10.5f});
                }
            }
        }
    }

    scene.flush(commands, out_hits);

    // 3D mode badge (top-right)
    const float badgeW = 92.0f;
    const float badgeH = 22.0f;
    const float bx = (std::max)(8.0f, width - badgeW - 10.0f);
    const float by = 8.0f;
    commands.draw_rect(bx, by, badgeW, badgeH, 6.0f,
                       zr::Paint::solid(zr::Color(0.09f, 0.12f, 0.17f, 0.84f)),
                       zr::Paint::solid(ecModel.getPaletteColor(0)), 1.0f);
    commands.draw_text("3D Orbit", bx + 12.0f, by + 5.0f, "sans-serif", 11.0f, true,
                       zr::Color(0.95f, 0.97f, 1.0f, 1.0f));
}

std::optional<gUIkits::UiActivatedItem> hit_test_chart_3d(
    const std::vector<HitRegion3D>& hits,
    float local_x,
    float local_y) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (zr::pointInPolygon(it->polygon, local_x, local_y)) {
            return gUIkits::UiActivatedItem{it->id, it->series, it->value};
        }
    }
    return std::nullopt;
}

} // namespace gChart
