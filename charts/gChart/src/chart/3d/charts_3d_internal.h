#pragma once

#include "chart/3d/charts_3d_zbuffer.h"
#include "gChart/chart/charts.h"
#include "gChart/data/graph.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/geo_json.h"
#include "gChart/util/number.h"
#include "gChart/visual/visual.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gChart::chart::detail3d {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

inline float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec3 cross3(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline Vec3 normalize3(Vec3 v) {
    const float len = std::sqrt(dot3(v, v));
    return len > 1e-6f ? Vec3{v.x / len, v.y / len, v.z / len} : Vec3{0.0f, 1.0f, 0.0f};
}

struct Camera3D {
    float cx = 0.0f;
    float cy = 0.0f;
    float focal = 380.0f;
    float distance = 3.85f;
    float centerY = 0.0f;
    bool orthographic = false;
    float orthoScale = 100.0f;
    float sinYaw = 0.0f, cosYaw = 1.0f;
    float sinPitch = 0.0f, cosPitch = 1.0f;

    Camera3D(float w, float h, float alphaDeg, float betaDeg, float dist, float yCenter = 0.0f,
             bool ortho = false, float orthoSize = 100.0f, float panX = 0.0f, float panY = 0.0f)
        : cx(w * 0.5f + panX), cy(h * 0.54f + panY),
          focal((std::min)(w, h) * 1.32f),
          distance(std::clamp(dist, 1.4f, 12.0f)),
          centerY(yCenter),
          orthographic(ortho),
          orthoScale(((std::min)(w, h) * 0.34f) * (100.0f / std::clamp(orthoSize, 30.0f, 320.0f))) {
        const float yaw = betaDeg * kDegToRad;
        const float pitch = std::clamp(alphaDeg, -80.0f, 85.0f) * kDegToRad;
        sinYaw = std::sin(yaw);
        cosYaw = std::cos(yaw);
        sinPitch = std::sin(pitch);
        cosPitch = std::cos(pitch);
    }

    // World space: X = right, Y = up, Z = towards viewer
    Vec3 toCam(Vec3 p) const {
        const float py = p.y - centerY;
        const float x1 = p.x * cosYaw + p.z * sinYaw;
        const float z1 = -p.x * sinYaw + p.z * cosYaw;
        const float y2 = py * cosPitch - z1 * sinPitch;
        const float z2 = py * sinPitch + z1 * cosPitch;
        return {x1, y2, z2};
    }

    Vec3 rotateDirToCam(Vec3 v) const {
        const float x1 = v.x * cosYaw + v.z * sinYaw;
        const float z1 = -v.x * sinYaw + v.z * cosYaw;
        const float y2 = v.y * cosPitch - z1 * sinPitch;
        const float z2 = v.y * sinPitch + z1 * cosPitch;
        return {x1, y2, z2};
    }

    // Camera position direction in world space (for adaptive wall & hemisphere tests)
    Vec3 viewDirWorld() const {
        // Inverse of rotation applied to (0, 0, 1)
        const float y1 = sinPitch;
        const float z1 = cosPitch;
        return normalize3({-z1 * sinYaw, y1, z1 * cosYaw});
    }

    zr::Vec2 project(Vec3 p, float* outDepth = nullptr, float* outScale = nullptr) const {
        const Vec3 c = toCam(p);
        const float s = orthographic
            ? orthoScale
            : (focal / (std::max)(0.45f, distance - c.z));
        if (outDepth) *outDepth = c.z;
        if (outScale) *outScale = s;
        return {cx + c.x * s, cy - c.y * s};
    }
};

struct Light3D {
    Vec3 dir = normalize3({-0.45f, 0.80f, 0.55f});
    float mainIntensity = 0.48f;
    float ambientIntensity = 0.52f;
    bool shadow = false;
};

inline Light3D parseLight3D(const ComponentModel* host) {
    Light3D lt;
    if (!host || !host->has("light", true)) return lt;
    const auto lightM = host->getModel("light");
    if (lightM.has("main", true)) {
        const auto mainM = lightM.getModel("main");
        const float alpha = mainM.getFloat("alpha", 50.0f, true) * kDegToRad;
        const float beta = mainM.getFloat("beta", -35.0f, true) * kDegToRad;
        lt.dir = normalize3({std::cos(alpha) * std::sin(beta), std::sin(alpha), std::cos(alpha) * std::cos(beta)});
        lt.mainIntensity = std::clamp(mainM.getFloat("intensity", 1.0f, true) * 0.48f, 0.05f, 1.0f);
        lt.shadow = mainM.getBool("shadow", false, true);
    }
    if (lightM.has("ambient", true)) {
        const auto ambM = lightM.getModel("ambient");
        lt.ambientIntensity = std::clamp(ambM.getFloat("intensity", 0.52f, true), 0.12f, 0.95f);
    }
    return lt;
}

inline zr::Color shadeBlinnPhong(zr::Color base, Vec3 worldNormal, Vec3 viewDir,
                          const std::string& shading = "lambert", bool highlighted = false,
                          const Light3D& light = Light3D{}) {
    if (shading == "color") {
        return highlighted ? util::liftColor(base, 0.14f) : base;
    }
    Vec3 n = normalize3(worldNormal);
    if (dot3(n, viewDir) < 0.0f) n = n * -1.0f; // double-sided surface shading
    const float ndotl = (std::max)(0.0f, dot3(n, light.dir));
    float spec = 0.0f;
    if (shading == "realistic" || shading == "lambert") {
        const Vec3 halfV = normalize3(light.dir + viewDir);
        spec = std::pow((std::max)(0.0f, dot3(n, halfV)), 20.0f) * (shading == "realistic" ? 0.28f : 0.14f);
    }
    float diff = light.ambientIntensity + light.mainIntensity * ndotl;
    if (highlighted) diff *= 1.15f;
    return zr::Color(
        std::clamp(base.r * diff + spec, 0.0f, 1.0f),
        std::clamp(base.g * diff + spec, 0.0f, 1.0f),
        std::clamp(base.b * diff + spec, 0.0f, 1.0f),
        base.a);
}

inline zr::Color defaultHeightColor(float t) {
    // Crisp ECharts-GL Viridis/Spectral-inspired gradient (deep blue -> cyan -> emerald -> amber -> crimson)
    static const zr::Color kStops[5] = {
        {0.19f, 0.21f, 0.58f, 1.0f},
        {0.27f, 0.46f, 0.71f, 1.0f},
        {0.45f, 0.76f, 0.65f, 1.0f},
        {0.99f, 0.88f, 0.56f, 1.0f},
        {0.84f, 0.24f, 0.31f, 1.0f}
    };
    const float clamped = std::clamp(t, 0.0f, 1.0f) * 4.0f;
    const int idx = (std::min)(3, static_cast<int>(std::floor(clamped)));
    return util::lerpColor(kStops[idx], kStops[idx + 1], clamped - static_cast<float>(idx));
}

struct SceneItem3D {
    enum class Kind { Poly, Line, Sphere };
    Kind kind = Kind::Poly;
    int layer = 2;
    float depth = 0.0f;

    // Poly / Line / Sphere geometry
    std::vector<zr::Vec2> pts;
    std::vector<float> vertDepths;
    zr::Vec2 p0{}, p1{};
    float z0 = 0.0f, z1 = 0.0f;
    float radius = 4.0f;
    float sphereDepthScale = 0.02f;

    // Style
    zr::Color fill{};
    zr::Color stroke{};
    float strokeW = 0.0f;
    bool hasFill = true;

    // Semantic datum
    bool hasDatum = false;
    bool isPieSlice = false;
    int seriesIndex = -1;
    int dataIndex = -1;
    std::string dataId;
    std::string dataName;
    std::string seriesName;
    double value = 0.0;
    zr::Color baseColor{};
};

struct Label3D {
    std::string text;
    zr::Vec2 pos;
    zr::Color color;
    float fontSize = 10.5f;
    zr::TextAlign align = zr::TextAlign::Center;
};

struct Scene3DBuilder {
    const Camera3D& cam;
    Vec3 viewDir;
    Light3D light;
    std::vector<SceneItem3D> items;
    std::vector<Label3D> labels;

    explicit Scene3DBuilder(const Camera3D& c, Light3D lt = Light3D{})
        : cam(c), viewDir(c.viewDirWorld()), light(lt) {}

    void addPoly(const std::vector<Vec3>& worldPts,
                 zr::Color fill, zr::Color stroke, float strokeW, int layer,
                 bool hasDatum = false, int sIdx = -1, int dIdx = -1,
                 const std::string& id = {}, const std::string& name = {},
                 const std::string& sName = {}, double val = 0.0, zr::Color baseCol = {},
                 bool isPieSlice = false) {
        if (worldPts.size() < 3) return;
        SceneItem3D it;
        it.kind = SceneItem3D::Kind::Poly;
        it.layer = layer;
        it.pts.reserve(worldPts.size());
        it.vertDepths.reserve(worldPts.size());
        float dSum = 0.0f;
        for (const auto& wp : worldPts) {
            float d = 0.0f;
            it.pts.push_back(cam.project(wp, &d));
            it.vertDepths.push_back(d);
            dSum += d;
        }
        it.depth = dSum / static_cast<float>(worldPts.size());
        it.fill = fill;
        it.stroke = stroke;
        it.strokeW = strokeW;
        it.hasFill = fill.a > 0.0f;
        it.hasDatum = hasDatum;
        it.isPieSlice = isPieSlice;
        it.seriesIndex = sIdx;
        it.dataIndex = dIdx;
        it.dataId = id;
        it.dataName = name;
        it.seriesName = sName;
        it.value = val;
        it.baseColor = baseCol.a > 0.0f ? baseCol : fill;
        items.push_back(std::move(it));
    }

    void addLine(Vec3 a, Vec3 b, zr::Color col, float width = 1.0f, int layer = 1,
                 bool hasDatum = false, int sIdx = -1, int dIdx = -1,
                 const std::string& id = {}, const std::string& name = {},
                 const std::string& sName = {}, double val = 0.0, zr::Color baseCol = {}) {
        float da = 0.0f, db = 0.0f;
        SceneItem3D it;
        it.kind = SceneItem3D::Kind::Line;
        it.layer = layer;
        it.p0 = cam.project(a, &da);
        it.p1 = cam.project(b, &db);
        it.z0 = da;
        it.z1 = db;
        it.depth = (da + db) * 0.5f;
        it.stroke = col;
        it.strokeW = width;
        it.hasFill = false;
        it.hasDatum = hasDatum;
        it.seriesIndex = sIdx;
        it.dataIndex = dIdx;
        it.dataId = id;
        it.dataName = name;
        it.seriesName = sName;
        it.value = val;
        it.baseColor = baseCol.a > 0.0f ? baseCol : col;
        items.push_back(std::move(it));
    }

    void addSphere(Vec3 center, float worldRadiusPx, zr::Color baseCol, int layer,
                   bool hasDatum, int sIdx, int dIdx,
                   const std::string& id, const std::string& name,
                   const std::string& sName, double val) {
        float d = 0.0f, sc = 100.0f;
        const zr::Vec2 p = cam.project(center, &d, &sc);
        const float refScale = cam.orthographic ? cam.orthoScale : (cam.focal / cam.distance);
        const float perspFactor = std::clamp(sc / (std::max)(1.0f, refScale), 0.55f, 1.85f);
        SceneItem3D it;
        it.kind = SceneItem3D::Kind::Sphere;
        it.layer = layer;
        it.depth = d;
        it.p0 = p;
        it.sphereDepthScale = sc > 1e-3f ? (worldRadiusPx * perspFactor / sc) : 0.02f;
        it.radius = (std::max)(2.5f, worldRadiusPx * perspFactor);
        it.fill = baseCol;
        it.stroke = util::liftColor(baseCol, -0.25f);
        it.strokeW = 0.8f;
        it.hasDatum = hasDatum;
        it.seriesIndex = sIdx;
        it.dataIndex = dIdx;
        it.dataId = id;
        it.dataName = name;
        it.seriesName = sName;
        it.value = val;
        it.baseColor = baseCol;
        items.push_back(std::move(it));
    }

    void addPrism(float x0, float x1, float y0, float y1, float z0, float z1,
                  zr::Color base, const std::string& shading, bool highlighted,
                  int sIdx, int dIdx, const std::string& id, const std::string& name,
                  const std::string& sName, double val, float bevelSize = 0.0f) {
        const zr::Color border = util::liftColor(base, -0.26f);
        const float topY = (std::max)(y0, y1);
        const float botY = (std::min)(y0, y1);
        const float w = std::abs(x1 - x0);
        const float d = std::abs(z1 - z0);
        const float h = topY - botY;
        const float bv = bevelSize > 1e-3f
            ? (std::min)({std::clamp(bevelSize, 0.0f, 0.45f) * (std::min)(w, d) * 0.45f, h * 0.28f})
            : 0.0f;

        if (bv > 0.004f) {
            const float midY = topY - bv;
            const float bx0 = x0 + bv, bx1 = x1 - bv;
            const float bz0 = z0 + bv, bz1 = z1 - bv;
            // Lower vertical shaft
            addPoly({{x0, botY, z1}, {x1, botY, z1}, {x1, midY, z1}, {x0, midY, z1}},
                    shadeBlinnPhong(base, {0, 0, 1}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, botY, z0}, {x0, botY, z0}, {x0, midY, z0}, {x1, midY, z0}},
                    shadeBlinnPhong(base, {0, 0, -1}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, botY, z1}, {x1, botY, z0}, {x1, midY, z0}, {x1, midY, z1}},
                    shadeBlinnPhong(base, {1, 0, 0}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x0, botY, z0}, {x0, botY, z1}, {x0, midY, z1}, {x0, midY, z0}},
                    shadeBlinnPhong(base, {-1, 0, 0}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            // 4 chamfered bevel crown faces
            addPoly({{x0, midY, z1}, {x1, midY, z1}, {bx1, topY, bz1}, {bx0, topY, bz1}},
                    shadeBlinnPhong(base, normalize3({0, 1, 1}), viewDir, shading, highlighted, light),
                    border, 0.5f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, midY, z0}, {x0, midY, z0}, {bx0, topY, bz0}, {bx1, topY, bz0}},
                    shadeBlinnPhong(base, normalize3({0, 1, -1}), viewDir, shading, highlighted, light),
                    border, 0.5f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, midY, z1}, {x1, midY, z0}, {bx1, topY, bz0}, {bx1, topY, bz1}},
                    shadeBlinnPhong(base, normalize3({1, 1, 0}), viewDir, shading, highlighted, light),
                    border, 0.5f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x0, midY, z0}, {x0, midY, z1}, {bx0, topY, bz1}, {bx0, topY, bz0}},
                    shadeBlinnPhong(base, normalize3({-1, 1, 0}), viewDir, shading, highlighted, light),
                    border, 0.5f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            // Inset top cap
            addPoly({{bx0, topY, bz0}, {bx1, topY, bz0}, {bx1, topY, bz1}, {bx0, topY, bz1}},
                    shadeBlinnPhong(base, {0, 1, 0}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            return;
        }

        // Top (+y)
        addPoly({{x0, topY, z0}, {x1, topY, z0}, {x1, topY, z1}, {x0, topY, z1}},
                shadeBlinnPhong(base, {0, 1, 0}, viewDir, shading, highlighted, light),
                border, 0.6f, 2, true, sIdx, dIdx, id, name, sName, val, base);
        // Front (+z)
        addPoly({{x0, botY, z1}, {x1, botY, z1}, {x1, topY, z1}, {x0, topY, z1}},
                shadeBlinnPhong(base, {0, 0, 1}, viewDir, shading, highlighted, light),
                border, 0.6f, 2, true, sIdx, dIdx, id, name, sName, val, base);
        // Back (-z)
        addPoly({{x1, botY, z0}, {x0, botY, z0}, {x0, topY, z0}, {x1, topY, z0}},
                shadeBlinnPhong(base, {0, 0, -1}, viewDir, shading, highlighted, light),
                border, 0.6f, 2, true, sIdx, dIdx, id, name, sName, val, base);
        // Right (+x)
        addPoly({{x1, botY, z1}, {x1, botY, z0}, {x1, topY, z0}, {x1, topY, z1}},
                shadeBlinnPhong(base, {1, 0, 0}, viewDir, shading, highlighted, light),
                border, 0.6f, 2, true, sIdx, dIdx, id, name, sName, val, base);
        // Left (-x)
        addPoly({{x0, botY, z0}, {x0, botY, z1}, {x0, topY, z1}, {x0, topY, z0}},
                shadeBlinnPhong(base, {-1, 0, 0}, viewDir, shading, highlighted, light),
                border, 0.6f, 2, true, sIdx, dIdx, id, name, sName, val, base);
    }

    void addColumnShape(const std::string& shape, float cx, float cz, float rx, float rz,
                        float y0, float y1, zr::Color base, const std::string& shading,
                        bool highlighted, int sIdx, int dIdx, const std::string& id,
                        const std::string& name, const std::string& sName, double val) {
        const float topY = (std::max)(y0, y1);
        const float botY = (std::min)(y0, y1);
        const zr::Color border = util::liftColor(base, -0.24f);
        const int sides = (shape == "hex" || shape == "hexagon") ? 6 : 8;
        const bool isCone = (shape == "cone" || shape == "pyramid");

        std::vector<Vec3> botRing, topRing;
        botRing.reserve(static_cast<std::size_t>(sides));
        topRing.reserve(static_cast<std::size_t>(sides));
        for (int k = 0; k < sides; ++k) {
            const float ang = (2.0f * kPi * static_cast<float>(k)) / static_cast<float>(sides);
            const float px = cx + std::cos(ang) * rx;
            const float pz = cz + std::sin(ang) * rz;
            botRing.push_back({px, botY, pz});
            topRing.push_back({px, topY, pz});
        }
        const Vec3 apex{cx, topY, cz};
        for (int k = 0; k < sides; ++k) {
            const int kn = (k + 1) % sides;
            const float midAng = (2.0f * kPi * (static_cast<float>(k) + 0.5f)) / static_cast<float>(sides);
            if (isCone) {
                const Vec3 n = normalize3({std::cos(midAng), 0.45f, std::sin(midAng)});
                addPoly({botRing[static_cast<std::size_t>(k)], botRing[static_cast<std::size_t>(kn)], apex},
                        shadeBlinnPhong(base, n, viewDir, shading, highlighted, light),
                        border, 0.5f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            } else {
                const Vec3 n = normalize3({std::cos(midAng), 0.0f, std::sin(midAng)});
                addPoly({botRing[static_cast<std::size_t>(k)], botRing[static_cast<std::size_t>(kn)],
                         topRing[static_cast<std::size_t>(kn)], topRing[static_cast<std::size_t>(k)]},
                        shadeBlinnPhong(base, n, viewDir, shading, highlighted, light),
                        border, 0.45f, 2, true, sIdx, dIdx, id, name, sName, val, base);
            }
        }
        if (!isCone) {
            addPoly(topRing, shadeBlinnPhong(base, {0, 1, 0}, viewDir, shading, highlighted, light),
                    border, 0.55f, 2, true, sIdx, dIdx, id, name, sName, val, base);
        }
    }

    void addScatterGlyph(const std::string& symbol, Vec3 center, float sizePx,
                         zr::Color base, const std::string& shading, bool highlighted, int layer,
                         int sIdx, int dIdx, const std::string& id, const std::string& name,
                         const std::string& sName, double val) {
        if (symbol.empty() || symbol == "sphere" || symbol == "circle") {
            addSphere(center, sizePx * 0.5f, base, layer, true, sIdx, dIdx, id, name, sName, val);
            return;
        }
        float d = 0.0f, sc = 100.0f;
        cam.project(center, &d, &sc);
        const float r = std::clamp((sizePx * 0.55f) / (std::max)(40.0f, sc), 0.025f, 0.16f);
        const zr::Color border = util::liftColor(base, -0.25f);

        if (symbol == "cube" || symbol == "box" || symbol == "rect") {
            const float x0 = center.x - r, x1 = center.x + r;
            const float y0 = center.y - r, y1 = center.y + r;
            const float z0 = center.z - r, z1 = center.z + r;
            addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}},
                    shadeBlinnPhong(base, {0, 1, 0}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}},
                    shadeBlinnPhong(base, {0, -1, 0}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}},
                    shadeBlinnPhong(base, {0, 0, 1}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}},
                    shadeBlinnPhong(base, {0, 0, -1}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}},
                    shadeBlinnPhong(base, {1, 0, 0}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}},
                    shadeBlinnPhong(base, {-1, 0, 0}, viewDir, shading, highlighted, light),
                    border, 0.6f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            return;
        }

        if (symbol == "octahedron" || symbol == "diamond") {
            const float rr = r * 1.25f;
            const Vec3 top = center + Vec3{0, rr, 0};
            const Vec3 bot = center + Vec3{0, -rr, 0};
            const Vec3 ring[4] = {
                center + Vec3{rr, 0, 0}, center + Vec3{0, 0, rr},
                center + Vec3{-rr, 0, 0}, center + Vec3{0, 0, -rr}
            };
            for (int k = 0; k < 4; ++k) {
                const Vec3& a = ring[k];
                const Vec3& b = ring[(k + 1) % 4];
                const Vec3 nt = normalize3(cross3(a - top, b - top));
                const Vec3 nb = normalize3(cross3(b - bot, a - bot));
                addPoly({top, a, b}, shadeBlinnPhong(base, nt, viewDir, shading, highlighted, light),
                        border, 0.55f, layer, true, sIdx, dIdx, id, name, sName, val, base);
                addPoly({bot, b, a}, shadeBlinnPhong(base, nb, viewDir, shading, highlighted, light),
                        border, 0.55f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            }
            return;
        }

        if (symbol == "pyramid" || symbol == "triangle") {
            const float rr = r * 1.18f;
            const Vec3 apex = center + Vec3{0, rr * 1.2f, 0};
            const Vec3 basePts[4] = {
                center + Vec3{-rr, -rr * 0.7f, rr},
                center + Vec3{rr, -rr * 0.7f, rr},
                center + Vec3{rr, -rr * 0.7f, -rr},
                center + Vec3{-rr, -rr * 0.7f, -rr}
            };
            addPoly({basePts[0], basePts[1], basePts[2], basePts[3]},
                    shadeBlinnPhong(base, {0, -1, 0}, viewDir, shading, highlighted, light),
                    border, 0.55f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            for (int k = 0; k < 4; ++k) {
                const Vec3& a = basePts[k];
                const Vec3& b = basePts[(k + 1) % 4];
                const Vec3 nf = normalize3(cross3(b - a, apex - a));
                addPoly({a, b, apex}, shadeBlinnPhong(base, nf, viewDir, shading, highlighted, light),
                        border, 0.55f, layer, true, sIdx, dIdx, id, name, sName, val, base);
            }
            return;
        }

        addSphere(center, sizePx * 0.5f, base, layer, true, sIdx, dIdx, id, name, sName, val);
    }

    void emitToStorage(RenderContext& ctx, const std::string& groupId, int baseZ) {
        std::stable_sort(items.begin(), items.end(), [](const SceneItem3D& a, const SceneItem3D& b) {
            if (a.layer != b.layer) return a.layer < b.layer;
            return a.depth < b.depth; // painter's algorithm: far -> near
        });

        auto group = std::make_shared<zr::Group>();
        group->id = groupId;
        group->z = baseZ;

        // Per-pixel Z-buffer rasterization for true 3D occlusion on gCanvas
        const int zbW = (std::max)(1, static_cast<int>(std::lround(ctx.width)));
        const int zbH = (std::max)(1, static_cast<int>(std::lround(ctx.height)));
        if (!items.empty()) {
            ZBuffer3D zbuf(zbW, zbH);
            // Layer bias keeps background floor/axes cleanly behind data geometry while
            // preserving exact per-pixel Z-testing within every 3D mesh layer.
            for (std::size_t idx = 0; idx < items.size(); ++idx) {
                const auto& it = items[idx];
                const float layerBias = static_cast<float>(it.layer) * 16.0f;
                const std::int32_t hitIdx = it.hasDatum ? static_cast<std::int32_t>(idx) : -1;
                if (it.kind == SceneItem3D::Kind::Poly) {
                    std::vector<float> biasedDepths = it.vertDepths;
                    for (float& d : biasedDepths) d += layerBias;
                    zbuf.rasterizePolygon(it.pts, biasedDepths, it.fill, it.hasFill,
                                          it.stroke, it.strokeW, hitIdx);
                } else if (it.kind == SceneItem3D::Kind::Sphere) {
                    zbuf.rasterizeSphere(it.p0, it.radius, it.depth + layerBias,
                                         it.sphereDepthScale, it.fill, it.stroke, it.strokeW, hitIdx);
                } else {
                    zbuf.rasterizeLine(it.p0, it.z0 + layerBias, it.p1, it.z1 + layerBias,
                                       it.stroke, it.strokeW, hitIdx);
                }
            }
            auto* surf = group->addNew<zr::RasterSurface>();
            surf->rx = 0.0f;
            surf->ry = 0.0f;
            surf->width = ctx.width;
            surf->height = ctx.height;
            surf->pixelWidth = zbW;
            surf->pixelHeight = zbH;
            surf->rgba = zbuf.rgba();
            surf->silent = true;
            surf->z = baseZ + 2;
        }

        for (const auto& it : items) {
            if (it.kind == SceneItem3D::Kind::Line) {
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = it.p0.x; ln->y1 = it.p0.y;
                ln->x2 = it.p1.x; ln->y2 = it.p1.y;
                ln->z = baseZ + it.layer;
                ln->zbufBacked = true;
                ln->style.stroke = zr::Paint::solid(it.stroke);
                ln->style.lineWidth = it.strokeW;
                if (it.hasDatum) {
                    ln->ecData.hasDatum = true;
                    ln->ecData.seriesIndex = it.seriesIndex;
                    ln->ecData.dataIndex = it.dataIndex;
                    ln->ecData.dataId = it.dataId;
                    ln->ecData.dataName = it.dataName;
                    ln->ecData.seriesName = it.seriesName;
                    ln->ecData.value = it.value;
                    applyDatumInteractionState(*ln, ctx, it.dataId, it.seriesName, it.baseColor);
                } else {
                    ln->silent = true;
                }
            } else if (it.kind == SceneItem3D::Kind::Sphere) {
                auto* c = group->addNew<zr::Circle>();
                c->cx = it.p0.x; c->cy = it.p0.y; c->r = it.radius;
                c->z = baseZ + it.layer;
                c->zbufBacked = true;
                c->style.fill = zr::Paint::solid(it.radius >= 4.5f ? util::liftColor(it.fill, -0.08f) : it.fill);
                c->style.stroke = zr::Paint::solid(it.stroke);
                c->style.lineWidth = it.strokeW;
                if (it.hasDatum) {
                    c->ecData.hasDatum = true;
                    c->ecData.seriesIndex = it.seriesIndex;
                    c->ecData.dataIndex = it.dataIndex;
                    c->ecData.dataId = it.dataId;
                    c->ecData.dataName = it.dataName;
                    c->ecData.seriesName = it.seriesName;
                    c->ecData.value = it.value;
                    applyDatumInteractionState(*c, ctx, it.dataId, it.seriesName, it.baseColor);
                } else {
                    c->silent = true;
                }
                if (it.radius >= 4.5f) {
                    auto* lit = group->addNew<zr::Circle>();
                    lit->cx = it.p0.x - it.radius * 0.16f;
                    lit->cy = it.p0.y - it.radius * 0.16f;
                    lit->r = it.radius * 0.66f;
                    lit->z = baseZ + it.layer;
                    lit->zbufBacked = true;
                    lit->silent = true;
                    lit->style.fill = zr::Paint::solid(util::withAlpha(util::liftColor(it.fill, 0.24f), 0.58f));

                    auto* spec = group->addNew<zr::Circle>();
                    spec->cx = it.p0.x - it.radius * 0.30f;
                    spec->cy = it.p0.y - it.radius * 0.30f;
                    spec->r = (std::max)(1.2f, it.radius * 0.26f);
                    spec->z = baseZ + it.layer;
                    spec->zbufBacked = true;
                    spec->silent = true;
                    spec->style.fill = zr::Paint::solid(zr::Color(1.0f, 1.0f, 1.0f, 0.50f));
                }
            } else {
                auto* poly = group->addNew<zr::Polygon>();
                poly->points = it.pts;
                poly->z = baseZ + it.layer;
                poly->zbufBacked = true;
                if (it.hasFill) poly->style.fill = zr::Paint::solid(it.fill);
                if (it.strokeW > 0.0f && it.stroke.a > 0.0f) {
                    poly->style.stroke = zr::Paint::solid(it.stroke);
                    poly->style.lineWidth = it.strokeW;
                }
                if (it.hasDatum) {
                    poly->ecData.hasDatum = true;
                    poly->ecData.isPieSlice = it.isPieSlice;
                    poly->ecData.seriesIndex = it.seriesIndex;
                    poly->ecData.dataIndex = it.dataIndex;
                    poly->ecData.dataId = it.dataId;
                    poly->ecData.dataName = it.dataName;
                    poly->ecData.seriesName = it.seriesName;
                    poly->ecData.value = it.value;
                    applyDatumInteractionState(*poly, ctx, it.dataId, it.seriesName, it.baseColor);
                } else {
                    poly->silent = true;
                }
            }
        }

        for (const auto& l : labels) {
            auto* t = group->addNew<zr::Text>();
            t->text = l.text;
            t->tx = l.pos.x; t->ty = l.pos.y;
            t->silent = true;
            t->z = baseZ + 6;
            t->style.fontFamily = ctx.ecModel.fontFamily();
            t->style.fontSize = l.fontSize;
            t->style.textAlign = l.align;
            t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            t->style.textFill = l.color;
            t->style.hasTextFill = true;
        }

        ctx.storage.addRoot(group);
    }
};

struct Axis3DInfo {
    bool isCategory = false;
    bool isLog = false;
    bool inverse = false;
    double logBase = 10.0;
    int splitNumber = 4;
    bool showLabels = true;
    bool showSplitLine = true;
    std::string labelFormatter;
    std::vector<std::string> categories;
    double minVal = 0.0;
    double maxVal = 1.0;
    std::string name;

    double resolveCoord(const Option& v, std::size_t fallbackIdx) const {
        if (v.is_string() && isCategory) {
            const auto& s = v.get_ref<const std::string&>();
            for (std::size_t i = 0; i < categories.size(); ++i) {
                if (categories[i] == s) return static_cast<double>(i);
            }
        }
        if (auto n = util::tryToNumber(v)) return *n;
        return static_cast<double>(fallbackIdx);
    }

    float normalize(double v, bool onBand) const {
        float t = 0.5f;
        if (isCategory) {
            const double count = (std::max)(1.0, static_cast<double>(categories.size()));
            t = onBand
                ? static_cast<float>((v + 0.5) / count)
                : (count > 1.0 ? static_cast<float>(v / (count - 1.0)) : 0.5f);
        } else if (isLog) {
            const double loP = (std::max)(1e-6, minVal);
            const double hiP = (std::max)(loP * 1.0001, maxVal);
            const double invLog = 1.0 / std::log((std::max)(1.1, logBase));
            const double lLo = std::log(loP) * invLog;
            const double lHi = std::log(hiP) * invLog;
            const double lV = std::log((std::max)(loP, v)) * invLog;
            t = static_cast<float>(std::clamp((lV - lLo) / (std::max)(1e-9, lHi - lLo), 0.0, 1.0));
        } else {
            const double span = maxVal - minVal;
            t = std::abs(span) < 1e-9 ? 0.5f : static_cast<float>(std::clamp((v - minVal) / span, 0.0, 1.0));
        }
        return inverse ? (1.0f - t) : t;
    }

    double tickValue(float t) const {
        const float u = inverse ? (1.0f - t) : t;
        if (isLog) {
            const double loP = (std::max)(1e-6, minVal);
            const double hiP = (std::max)(loP * 1.0001, maxVal);
            const double invLog = 1.0 / std::log((std::max)(1.1, logBase));
            const double lLo = std::log(loP) * invLog;
            const double lHi = std::log(hiP) * invLog;
            return std::pow(logBase, lLo + (lHi - lLo) * static_cast<double>(u));
        }
        return minVal + (maxVal - minVal) * static_cast<double>(u);
    }

    std::string formatTick(const std::string& raw) const {
        if (labelFormatter.empty()) return raw;
        std::string out = labelFormatter;
        const std::string tok = "{value}";
        std::size_t pos = 0;
        while ((pos = out.find(tok, pos)) != std::string::npos) {
            out.replace(pos, tok.size(), raw);
            pos += raw.size();
        }
        return out;
    }
};

inline Vec3 lonLatToSphere(double lonDeg, double latDeg, float radius) {
    const float lon = static_cast<float>(lonDeg) * kDegToRad;
    const float lat = static_cast<float>(latDeg) * kDegToRad;
    const float cosLat = std::cos(lat);
    return {
        radius * cosLat * std::sin(lon),
        radius * std::sin(lat),
        radius * cosLat * std::cos(lon)
    };
}

// Lightweight recursive-descent math evaluator for ECharts-GL surface.equation formulas
// Supports +, -, *, /, ^, parentheses, variables (x, y, r, pi, e), and sin/cos/tan/exp/sqrt/abs/log.
class ExprEval3D {
public:
    ExprEval3D(std::string_view expr, double x, double y)
        : s_(expr), x_(x), y_(y), r_(std::hypot(x, y)) {}

    double eval() {
        pos_ = 0;
        const double v = parseAddSub();
        return std::isfinite(v) ? v : 0.0;
    }

private:
    void skipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
    }

    double parseAddSub() {
        double v = parseMulDiv();
        while (true) {
            skipWs();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == '+') { ++pos_; v += parseMulDiv(); }
            else if (s_[pos_] == '-') { ++pos_; v -= parseMulDiv(); }
            else break;
        }
        return v;
    }

    double parseMulDiv() {
        double v = parsePow();
        while (true) {
            skipWs();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == '*') { ++pos_; v *= parsePow(); }
            else if (s_[pos_] == '/') {
                ++pos_;
                const double d = parsePow();
                v = std::abs(d) > 1e-12 ? (v / d) : 0.0;
            } else break;
        }
        return v;
    }

    double parsePow() {
        double v = parseUnary();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '^') {
            ++pos_;
            v = std::pow(v, parsePow());
        }
        return v;
    }

    double parseUnary() {
        skipWs();
        if (pos_ < s_.size()) {
            if (s_[pos_] == '+') { ++pos_; return parseUnary(); }
            if (s_[pos_] == '-') { ++pos_; return -parseUnary(); }
        }
        return parsePrimary();
    }

    double parsePrimary() {
        skipWs();
        if (pos_ >= s_.size()) return 0.0;
        if (s_[pos_] == '(') {
            ++pos_;
            const double v = parseAddSub();
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ')') ++pos_;
            return v;
        }
        if (std::isalpha(static_cast<unsigned char>(s_[pos_]))) {
            const std::size_t start = pos_;
            while (pos_ < s_.size() && (std::isalnum(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '_')) ++pos_;
            const std::string_view id = s_.substr(start, pos_ - start);
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == '(') {
                ++pos_;
                const double arg = parseAddSub();
                skipWs();
                if (pos_ < s_.size() && s_[pos_] == ')') ++pos_;
                if (id == "sin") return std::sin(arg);
                if (id == "cos") return std::cos(arg);
                if (id == "tan") return std::tan(arg);
                if (id == "exp") return std::exp(arg);
                if (id == "sqrt") return std::sqrt((std::max)(0.0, arg));
                if (id == "abs") return std::abs(arg);
                if (id == "log" || id == "ln") return std::log((std::max)(1e-12, arg));
                return arg;
            }
            if (id == "x" || id == "u") return x_;
            if (id == "y" || id == "v") return y_;
            if (id == "r") return r_;
            if (id == "pi" || id == "PI") return static_cast<double>(kPi);
            if (id == "e" || id == "E") return 2.71828182845904523536;
            return 0.0;
        }
        const char* begin = s_.data() + pos_;
        char* end = nullptr;
        const double num = std::strtod(begin, &end);
        if (end > begin) {
            pos_ = static_cast<std::size_t>(end - s_.data());
            return num;
        }
        ++pos_;
        return 0.0;
    }

    std::string_view s_;
    std::size_t pos_ = 0;
    double x_ = 0.0, y_ = 0.0, r_ = 0.0;
};

struct GeneratedPoint3D {
    double x = 0.0, y = 0.0, z = 0.0;
};

inline double evaluateSurfacePresetOrExpr(const std::string& expr, double x, double y) {
    if (expr.empty() || expr == "sinc" || expr == "ripple") {
        const double r = std::hypot(x, y);
        return r < 1e-6 ? 1.0 : std::sin(r) / r;
    }
    if (expr == "wave") return std::sin(x) * std::cos(y);
    if (expr == "saddle") return (x * x - y * y) * 0.25;
    if (expr == "paraboloid") return (x * x + y * y) * 0.2;
    if (expr == "gaussian") return std::exp(-(x * x + y * y) * 0.4);
    if (expr == "peaks") {
        // Classic 3D Peaks function
        return 3.0 * (1.0 - x) * (1.0 - x) * std::exp(-(x * x) - (y + 1.0) * (y + 1.0))
             - 10.0 * (x / 5.0 - x * x * x - std::pow(y, 5.0)) * std::exp(-(x * x) - (y * y))
             - (1.0 / 3.0) * std::exp(-(x + 1.0) * (x + 1.0) - (y * y));
    }
    ExprEval3D ev(expr, x, y);
    return ev.eval();
}

inline std::vector<GeneratedPoint3D> generateEquationSurfacePoints(const SeriesModel& s) {
    std::vector<GeneratedPoint3D> out;
    const Option* eq = s.getRaw("equation", true);
    if (!eq || !eq->is_object()) return out;

    double xMin = -3.0, xMax = 3.0, xStep = 0.5;
    double yMin = -3.0, yMax = 3.0, yStep = 0.5;
    if (eq->contains("x") && (*eq)["x"].is_object()) {
        const auto& xo = (*eq)["x"];
        xMin = xo.value("min", xMin);
        xMax = xo.value("max", xMax);
        xStep = (std::max)(1e-3, xo.value("step", xStep));
    }
    if (eq->contains("y") && (*eq)["y"].is_object()) {
        const auto& yo = (*eq)["y"];
        yMin = yo.value("min", yMin);
        yMax = yo.value("max", yMax);
        yStep = (std::max)(1e-3, yo.value("step", yStep));
    }
    if (xMax <= xMin) xMax = xMin + 1.0;
    if (yMax <= yMin) yMax = yMin + 1.0;

    // Clamp grid resolution to <= 28x28 to keep painter's algorithm fast & crisp
    constexpr int kMaxGrid = 28;
    int nx = static_cast<int>(std::floor((xMax - xMin) / xStep)) + 1;
    int ny = static_cast<int>(std::floor((yMax - yMin) / yStep)) + 1;
    nx = std::clamp(nx, 2, kMaxGrid);
    ny = std::clamp(ny, 2, kMaxGrid);

    std::string expr = eq->value("expr", eq->value("preset", std::string{}));
    if (expr.empty() && eq->contains("z") && (*eq)["z"].is_string()) {
        expr = (*eq)["z"].get<std::string>();
    }

    out.reserve(static_cast<std::size_t>(nx * ny));
    for (int iy = 0; iy < ny; ++iy) {
        const double ty = static_cast<double>(iy) / static_cast<double>(ny - 1);
        const double y = yMin + (yMax - yMin) * ty;
        for (int ix = 0; ix < nx; ++ix) {
            const double tx = static_cast<double>(ix) / static_cast<double>(nx - 1);
            const double x = xMin + (xMax - xMin) * tx;
            const double z = evaluateSurfacePresetOrExpr(expr, x, y);
            out.push_back({x, y, z});
        }
    }
    return out;
}

struct ParametricSurfaceGrid {
    int nu = 0;
    int nv = 0;
    std::vector<GeneratedPoint3D> pts; // row-major [iv * nu + iu]
};

inline ParametricSurfaceGrid generateParametricSurfaceGrid(const SeriesModel& s) {
    ParametricSurfaceGrid grid;
    const Option* pe = s.getRaw("parametricEquation", true);
    if (!pe || !pe->is_object()) return grid;

    const std::string preset = pe->value("preset", pe->value("type", std::string{}));
    double uMin = 0.0, uMax = 2.0 * kPi, uStep = kPi / 12.0;
    double vMin = 0.0, vMax = 2.0 * kPi, vStep = kPi / 8.0;
    if (preset == "mobius") { vMin = -1.0; vMax = 1.0; vStep = 0.25; }
    else if (preset == "sphere") { vMin = 0.0; vMax = kPi; vStep = kPi / 12.0; }

    if (pe->contains("u") && (*pe)["u"].is_object()) {
        const auto& uo = (*pe)["u"];
        uMin = uo.value("min", uMin);
        uMax = uo.value("max", uMax);
        uStep = (std::max)(1e-3, uo.value("step", uStep));
    }
    if (pe->contains("v") && (*pe)["v"].is_object()) {
        const auto& vo = (*pe)["v"];
        vMin = vo.value("min", vMin);
        vMax = vo.value("max", vMax);
        vStep = (std::max)(1e-3, vo.value("step", vStep));
    }
    if (uMax <= uMin) uMax = uMin + 1.0;
    if (vMax <= vMin) vMax = vMin + 1.0;

    constexpr int kMaxGrid = 28;
    grid.nu = std::clamp(static_cast<int>(std::floor((uMax - uMin) / uStep)) + 1, 3, kMaxGrid);
    grid.nv = std::clamp(static_cast<int>(std::floor((vMax - vMin) / vStep)) + 1, 3, kMaxGrid);

    const std::string xExpr = pe->contains("x") && (*pe)["x"].is_string() ? (*pe)["x"].get<std::string>() : "";
    const std::string yExpr = pe->contains("y") && (*pe)["y"].is_string() ? (*pe)["y"].get<std::string>() : "";
    const std::string zExpr = pe->contains("z") && (*pe)["z"].is_string() ? (*pe)["z"].get<std::string>() : "";
    const bool useExpr = !xExpr.empty() && !yExpr.empty() && !zExpr.empty();

    grid.pts.reserve(static_cast<std::size_t>(grid.nu * grid.nv));
    for (int iv = 0; iv < grid.nv; ++iv) {
        const double v = vMin + (vMax - vMin) * static_cast<double>(iv) / static_cast<double>(grid.nv - 1);
        for (int iu = 0; iu < grid.nu; ++iu) {
            const double u = uMin + (uMax - uMin) * static_cast<double>(iu) / static_cast<double>(grid.nu - 1);
            double x = 0.0, y = 0.0, z = 0.0;
            if (useExpr) {
                x = ExprEval3D(xExpr, u, v).eval();
                y = ExprEval3D(yExpr, u, v).eval();
                z = ExprEval3D(zExpr, u, v).eval();
            } else if (preset == "mobius") {
                const double halfU = u * 0.5;
                const double rad = 1.6 + 0.55 * v * std::cos(halfU);
                x = rad * std::cos(u);
                y = rad * std::sin(u);
                z = 0.55 * v * std::sin(halfU);
            } else if (preset == "sphere") {
                x = std::sin(v) * std::cos(u);
                y = std::sin(v) * std::sin(u);
                z = std::cos(v);
            } else if (preset == "shell") {
                const double a = std::exp(0.12 * u);
                x = a * (1.2 + std::cos(v)) * std::cos(u);
                y = a * (1.2 + std::cos(v)) * std::sin(u);
                z = a * std::sin(v) + 0.25 * u;
            } else {
                // Default "torus"
                const double R = 1.85;
                const double r = 0.68;
                x = (R + r * std::cos(v)) * std::cos(u);
                y = (R + r * std::cos(v)) * std::sin(u);
                z = r * std::sin(v);
            }
            grid.pts.push_back({x, y, z});
        }
    }
    return grid;
}


void renderGlobeScene(RenderContext& ctx, const std::shared_ptr<ComponentModel>& globeComp);
void renderGeo3DScene(RenderContext& ctx);
void renderCartesian3DScene(RenderContext& ctx);
void renderGraph3DScene(RenderContext& ctx);
void renderFlowGLScene(RenderContext& ctx);
void renderPolygons3DScene(RenderContext& ctx);
void renderPie3DScene(RenderContext& ctx);

} // namespace gChart::chart::detail3d
