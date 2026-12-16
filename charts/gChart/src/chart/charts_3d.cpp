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

namespace gChart::chart {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 cross3(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

Vec3 normalize3(Vec3 v) {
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

Light3D parseLight3D(const ComponentModel* host) {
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

zr::Color shadeBlinnPhong(zr::Color base, Vec3 worldNormal, Vec3 viewDir,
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

zr::Color defaultHeightColor(float t) {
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
    zr::Vec2 p0{}, p1{};
    float radius = 4.0f;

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
        float dSum = 0.0f;
        for (const auto& wp : worldPts) {
            float d = 0.0f;
            it.pts.push_back(cam.project(wp, &d));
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

        for (const auto& it : items) {
            if (it.kind == SceneItem3D::Kind::Line) {
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = it.p0.x; ln->y1 = it.p0.y;
                ln->x2 = it.p1.x; ln->y2 = it.p1.y;
                ln->z = baseZ + it.layer;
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
                // Layered solid Phong sphere shading (base + lit diffuse disc + specular glint):
                // uses 0 GPU paint textures so multi-chart 3D scatter/network galleries never
                // hit gCanvas path paint texture count limits.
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
                    lit->silent = true;
                    lit->style.fill = zr::Paint::solid(util::withAlpha(util::liftColor(it.fill, 0.24f), 0.58f));

                    auto* spec = group->addNew<zr::Circle>();
                    spec->cx = it.p0.x - it.radius * 0.30f;
                    spec->cy = it.p0.y - it.radius * 0.30f;
                    spec->r = (std::max)(1.2f, it.radius * 0.26f);
                    spec->z = baseZ + it.layer;
                    spec->silent = true;
                    spec->style.fill = zr::Paint::solid(zr::Color(1.0f, 1.0f, 1.0f, 0.50f));
                }
            } else {
                auto* poly = group->addNew<zr::Polygon>();
                poly->points = it.pts;
                poly->z = baseZ + it.layer;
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

Vec3 lonLatToSphere(double lonDeg, double latDeg, float radius) {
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

double evaluateSurfacePresetOrExpr(const std::string& expr, double x, double y) {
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

std::vector<GeneratedPoint3D> generateEquationSurfacePoints(const SeriesModel& s) {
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

ParametricSurfaceGrid generateParametricSurfaceGrid(const SeriesModel& s) {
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

void renderGlobeScene(RenderContext& ctx, const std::shared_ptr<ComponentModel>& globeComp) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.0f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(globeComp.get());
    Scene3DBuilder scene(cam, light);

    const float R = 1.02f;
    float cDepth = 0.0f, cScale = 100.0f;
    const zr::Vec2 center2D = cam.project({0, 0, 0}, &cDepth, &cScale);
    // Exact perspective tangent-cone silhouette radius and horizon plane distance
    const float horizonDot = cam.orthographic ? 0.0f : (R / cam.distance);
    const float screenR = cam.orthographic
        ? (R * cam.orthoScale)
        : (R * cam.focal / std::sqrt((std::max)(0.1f, cam.distance * cam.distance - R * R)));

    auto bgGroup = std::make_shared<zr::Group>();
    bgGroup->id = "ec-globe-base";
    bgGroup->z = 1;

    // Optional globe.environment backdrop ("starfield" / "stars" / CSS color)
    if (globeComp && globeComp->has("environment", true)) {
        const std::string envStr = globeComp->getString("environment", "", true);
        if (envStr == "starfield" || envStr == "stars") {
            auto* sky = bgGroup->addNew<zr::Rect>();
            sky->rx = 0.0f; sky->ry = 0.0f;
            sky->width = ctx.width; sky->height = ctx.height;
            sky->silent = true; sky->z = 0;
            sky->style.fill = zr::Paint::solid(zr::Color(0.025f, 0.05f, 0.12f, 1.0f));

            // Deterministic cosmic starfield
            unsigned int seed = 0x5EED1234u;
            auto nextRand = [&]() -> float {
                seed = seed * 1664525u + 1013904223u;
                return static_cast<float>((seed >> 8) & 0xFFFFu) / 65535.0f;
            };
            for (int si = 0; si < 56; ++si) {
                const float sx = nextRand() * ctx.width;
                const float sy = nextRand() * ctx.height;
                const float sr = 0.7f + nextRand() * 1.4f;
                const float sa = 0.35f + nextRand() * 0.6f;
                auto* star = bgGroup->addNew<zr::Circle>();
                star->cx = sx; star->cy = sy; star->r = sr;
                star->silent = true; star->z = 0;
                star->style.fill = zr::Paint::solid(zr::Color(0.88f, 0.94f, 1.0f, sa));
            }
        } else if (auto envCol = util::parseColor(envStr)) {
            auto* sky = bgGroup->addNew<zr::Rect>();
            sky->rx = 0.0f; sky->ry = 0.0f;
            sky->width = ctx.width; sky->height = ctx.height;
            sky->silent = true; sky->z = 0;
            sky->style.fill = zr::Paint::solid(*envCol);
        }
    }

    // Atmosphere rim halo (customizable via globe.atmosphere: { show, color, offset })
    const bool showAtmo = !globeComp || !globeComp->has("atmosphere", true) ||
                          globeComp->getModel("atmosphere").getBool("show", true, true);
    if (showAtmo) {
        const auto atmoM = globeComp ? globeComp->getModel("atmosphere") : Model{};
        const zr::Color atmoCol = atmoM.getColor("color", true).value_or(zr::Color(0.28f, 0.68f, 1.0f, 1.0f));
        const float atmoOffset = std::clamp(atmoM.getFloat("offset", 6.0f, true), 2.0f, 22.0f);
        auto* halo = bgGroup->addNew<zr::Circle>();
        halo->cx = center2D.x; halo->cy = center2D.y; halo->r = screenR * (1.0f + atmoOffset * 0.01f);
        halo->silent = true; halo->z = 1;
        zr::RadialGradient haloGrad(0.5f, 0.5f, 0.52f);
        haloGrad.add_stop(0.82f, util::withAlpha(atmoCol, 0.0f));
        haloGrad.add_stop(0.96f, util::withAlpha(atmoCol, 0.30f));
        haloGrad.add_stop(1.0f, util::withAlpha(atmoCol, 0.0f));
        halo->style.fill = zr::Paint(haloGrad);
    }

    // Shaded Earth sphere
    const zr::Color oceanBase = globeComp && globeComp->has("baseColor", true)
        ? globeComp->getColor("baseColor", true).value_or(zr::Color(0.08f, 0.24f, 0.48f, 1.0f))
        : zr::Color(0.08f, 0.24f, 0.48f, 1.0f);
    auto* sphere = bgGroup->addNew<zr::Circle>();
    sphere->cx = center2D.x; sphere->cy = center2D.y; sphere->r = screenR;
    sphere->silent = true; sphere->z = 1;
    zr::RadialGradient earthGrad(0.36f, 0.32f, 0.72f);
    earthGrad.add_stop(0.0f, util::liftColor(oceanBase, 0.32f));
    earthGrad.add_stop(0.62f, oceanBase);
    earthGrad.add_stop(1.0f, util::liftColor(oceanBase, -0.45f));
    sphere->style.fill = zr::Paint(earthGrad);
    sphere->style.stroke = zr::Paint::solid(util::withAlpha(util::liftColor(oceanBase, 0.4f), 0.5f));
    sphere->style.lineWidth = 1.2f;
    ctx.storage.addRoot(bgGroup);

    const Vec3 viewDir = cam.viewDirWorld();
    const float surfR = R * 1.003f;
    const float horizonDist = surfR * horizonDot;
    const float horizonRingR = std::sqrt((std::max)(0.0f, surfR * surfR - horizonDist * horizonDist));
    const zr::Color gratCol = util::withAlpha(zr::Color(0.65f, 0.85f, 1.0f, 1.0f), 0.22f);

    auto projectToHorizonRim = [&](Vec3 p) -> Vec3 {
        Vec3 perp = p - viewDir * dot3(p, viewDir);
        const float plen = std::sqrt(dot3(perp, perp));
        if (plen < 1e-5f) return viewDir * surfR;
        return viewDir * horizonDist + perp * (horizonRingR / plen);
    };

    auto addClippedGlobeLine = [&](Vec3 a, Vec3 b, zr::Color col, float width, int layer) {
        const float fa = dot3(a, viewDir) - horizonDist;
        const float fb = dot3(b, viewDir) - horizonDist;
        if (fa < 0.0f && fb < 0.0f) return;
        Vec3 pa = a, pb = b;
        if (fa < 0.0f) {
            const float t = fa / (fa - fb);
            pa = projectToHorizonRim(a + (b - a) * t);
        } else if (fb < 0.0f) {
            const float t = fa / (fa - fb);
            pb = projectToHorizonRim(a + (b - a) * t);
        }
        scene.addLine(pa, pb, col, width, layer);
    };

    // Latitude parallels & longitude meridians (exact horizon-clipped)
    for (int lat = -60; lat <= 60; lat += 30) {
        for (int lon = -180; lon < 180; lon += 10) {
            addClippedGlobeLine(lonLatToSphere(lon, lat, surfR),
                                lonLatToSphere(lon + 10, lat, surfR), gratCol, 0.75f, 1);
        }
    }
    for (int lon = -180; lon < 180; lon += 30) {
        for (int lat = -80; lat < 80; lat += 10) {
            addClippedGlobeLine(lonLatToSphere(lon, lat, surfR),
                                lonLatToSphere(lon, lat + 10, surfR), gratCol, 0.75f, 1);
        }
    }

    // Real world coastlines on front hemisphere (with great-circle subdivision + exact Sutherland-Hodgman horizon clipping)
    util::GeoMapData landMap;
    if (globeComp && globeComp->has("map", true)) {
        if (const auto* reg = util::getRegisteredMap(globeComp->getString("map", "", true))) {
            landMap = *reg;
        }
    }
    if (landMap.regions.empty()) {
        if (const auto* worldReg = util::getRegisteredMap("world")) {
            landMap = *worldReg;
        }
    }
    zr::Color landCol = util::parseColor("#2d6a4f").value_or(zr::Color(0.2f, 0.5f, 0.35f, 1.0f));
    if (globeComp) {
        if (auto c = globeComp->getColor("landColor", true)) landCol = *c;
        else if (auto c2 = globeComp->getModel("itemStyle").getColor("areaColor", true)) landCol = *c2;
    }
    const zr::Color landStroke = util::withAlpha(util::liftColor(landCol, 0.38f), 0.35f);
    for (const auto& reg : landMap.regions) {
        for (const auto& poly : reg.polygons) {
            if (poly.size() < 3) continue;
            // Convert to 3D sphere points with great-circle subdivision for long edges
            std::vector<Vec3> ring3d;
            ring3d.reserve(poly.size() + 8);
            bool anyFront = false;
            for (std::size_t k = 0; k < poly.size(); ++k) {
                const auto& a = poly[k];
                const auto& b = poly[(k + 1) % poly.size()];
                const Vec3 va = lonLatToSphere(a.x, a.y, surfR);
                const Vec3 vb = lonLatToSphere(b.x, b.y, surfR);
                if (dot3(va, viewDir) >= horizonDist) anyFront = true;
                ring3d.push_back(va);
                const float cosAng = std::clamp(dot3(normalize3(va), normalize3(vb)), -1.0f, 1.0f);
                const float ang = std::acos(cosAng);
                if (ang > 0.14f) { // > ~8 deg: subdivide along great circle
                    const int subs = (std::min)(8, static_cast<int>(std::ceil(ang / 0.14f)));
                    for (int s = 1; s < subs; ++s) {
                        const float t = static_cast<float>(s) / static_cast<float>(subs);
                        const Vec3 mid = normalize3(va * (1.0f - t) + vb * t) * surfR;
                        if (dot3(mid, viewDir) >= horizonDist) anyFront = true;
                        ring3d.push_back(mid);
                    }
                }
            }
            if (!anyFront || ring3d.size() < 3) continue;

            // Exact Sutherland-Hodgman clipping against tangent horizon plane dot(p, viewDir) >= horizonDist
            std::vector<Vec3> clipped;
            clipped.reserve(ring3d.size() + 4);
            const std::size_t rn = ring3d.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& curr = ring3d[k];
                const Vec3& next = ring3d[(k + 1) % rn];
                const float fc = dot3(curr, viewDir) - horizonDist;
                const float fn = dot3(next, viewDir) - horizonDist;
                if (fc >= 0.0f) {
                    clipped.push_back(curr);
                    if (fn < 0.0f) {
                        const float t = fc / (fc - fn);
                        clipped.push_back(projectToHorizonRim(curr + (next - curr) * t));
                    }
                } else if (fn >= 0.0f) {
                    const float t = fc / (fc - fn);
                    clipped.push_back(projectToHorizonRim(curr + (next - curr) * t));
                }
            }
            if (clipped.size() >= 3) {
                Vec3 avgN{0, 0, 0};
                for (const auto& p : clipped) avgN = avgN + p;
                scene.addPoly(clipped, shadeBlinnPhong(landCol, normalize3(avgN), viewDir, "lambert", false, light),
                              landStroke, 0.5f, 1);
            }
        }
    }

    auto isVisibleOnGlobe = [&](Vec3 p) -> bool {
        const float dAlong = dot3(p, viewDir);
        if (dAlong >= horizonDist) return true;
        // Elevated point behind horizon plane is still visible if outside the sphere's silhouette cylinder
        const Vec3 perp = p - viewDir * dAlong;
        return dot3(perp, perp) > (R * R * 1.01f);
    };

    // Render globe-bound series: lines3D, scatter3D, bar3D
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        const auto& st = s->subType();
        if (st != "lines3D" && st != "scatter3D" && st != "bar3D") continue;
        if (s->has("coordinateSystem", true) && s->coordinateSystem() != "globe") continue;

        const zr::Color sCol = s->data().seriesColor;
        if (st == "lines3D") {
            const Option* rawData = s->getRaw("data", true);
            if (!rawData || !rawData->is_array()) continue;
            const auto ls = s->getModel("lineStyle");
            const zr::Color lineCol = ls.getColor("color", true).value_or(sCol);
            const float lineW = ls.getFloat("width", 1.8f, true);
            const auto eff = s->getModel("effect");
            const bool showEffect = eff.getBool("show", false, true);
            const float effSize = eff.getFloat("symbolSize", 6.5f, true);
            const float trailLen = std::clamp(eff.getFloat("trailLength", 0.22f, true), 0.05f, 0.5f);
            const zr::Color effCol = eff.getColor("color", true).value_or(util::liftColor(lineCol, 0.35f));

            for (std::size_t ri = 0; ri < rawData->size(); ++ri) {
                const auto& item = (*rawData)[ri];
                const Option* coords = item.is_array() ? &item
                    : (item.is_object() && item.contains("coords") && item["coords"].is_array() ? &item["coords"] : nullptr);
                if (!coords || coords->size() < 2) continue;
                const auto& c0 = (*coords)[0];
                const auto& c1 = (*coords)[1];
                if (!c0.is_array() || c0.size() < 2 || !c1.is_array() || c1.size() < 2) continue;
                const Vec3 p0 = lonLatToSphere(c0[0].get<double>(), c0[1].get<double>(), R * 1.01f);
                const Vec3 p1 = lonLatToSphere(c1[0].get<double>(), c1[1].get<double>(), R * 1.01f);
                const float chord = std::sqrt(dot3(p1 - p0, p1 - p0));
                const Vec3 midDir = normalize3(p0 + p1);
                const Vec3 ctrl = midDir * (R * (1.16f + 0.28f * chord));
                auto evalArc = [&](float t) -> Vec3 {
                    const float u = 1.0f - t;
                    return p0 * (u * u) + ctrl * (2.0f * u * t) + p1 * (t * t);
                };
                const std::string routeName = item.is_object()
                    ? item.value("name", "Route " + std::to_string(ri + 1))
                    : ("Route " + std::to_string(ri + 1));
                const std::string routeId = s->name() + "_route_" + std::to_string(ri);
                const double routeVal = (item.is_object() && item.contains("value") && item["value"].is_number())
                    ? item["value"].get<double>() : static_cast<double>(chord * 1000.0f);
                constexpr int kSegs = 20;
                Vec3 prev = p0;
                for (int k = 1; k <= kSegs; ++k) {
                    const Vec3 cur = evalArc(static_cast<float>(k) / static_cast<float>(kSegs));
                    if (isVisibleOnGlobe(prev) && isVisibleOnGlobe(cur)) {
                        scene.addLine(prev, cur, lineCol, lineW, 3, true,
                                      s->seriesIndex(), static_cast<int>(ri), routeId, routeName,
                                      s->name(), routeVal, lineCol);
                    }
                    prev = cur;
                }
                if (showEffect) {
                    const float headT = std::fmod(v3.effectPhase + static_cast<float>(ri) * 0.23f, 1.0f);
                    const Vec3 headPos = evalArc(headT);
                    if (isVisibleOnGlobe(headPos)) {
                        constexpr int kTrail = 5;
                        for (int tk = 0; tk < kTrail; ++tk) {
                            const float t0 = (std::max)(0.0f, headT - trailLen * static_cast<float>(kTrail - tk) / static_cast<float>(kTrail));
                            const float t1 = (std::max)(0.0f, headT - trailLen * static_cast<float>(kTrail - tk - 1) / static_cast<float>(kTrail));
                            if (t1 > t0 + 1e-4f) {
                                const Vec3 a = evalArc(t0), b = evalArc(t1);
                                if (isVisibleOnGlobe(a) && isVisibleOnGlobe(b)) {
                                    const float alpha = 0.25f + 0.7f * static_cast<float>(tk + 1) / static_cast<float>(kTrail);
                                    scene.addLine(a, b, util::withAlpha(effCol, alpha), lineW + 1.4f, 4);
                                }
                            }
                        }
                        scene.addSphere(headPos, effSize * 0.5f, effCol, 4, false, -1, -1, "", "", "", 0.0);
                    }
                }
            }
        } else if (st == "scatter3D") {
            const float symSz = s->getFloat("symbolSize", 10.0f, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 2) continue;
                const Vec3 p = lonLatToSphere(it.values[0], it.values[1], R * 1.012f);
                if (dot3(p, viewDir) < horizonDist) continue;
                const double val = it.values.size() >= 3 ? it.values[2] : it.values[1];
                const zr::Color col = it.visualColor.value_or(sCol);
                const float rPx = (it.visualSize.value_or(symSz)) * 0.5f;
                scene.addSphere(p, rPx, col, 4, true, s->seriesIndex(), static_cast<int>(i),
                                it.id, it.name, s->name(), val);
            }
        } else if (st == "bar3D") {
            double maxVal = 1.0;
            for (const auto& it : s->data().items()) {
                if (it.values.size() >= 3 && std::isfinite(it.values[2])) {
                    maxVal = (std::max)(maxVal, std::abs(it.values[2]));
                }
            }
            const std::string shading = s->getString("shading", "lambert", true);
            const float barRad = std::clamp(s->getFloat("barSize", 1.0f, true) * 0.024f, 0.014f, 0.055f);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const Vec3 base = lonLatToSphere(it.values[0], it.values[1], R * 1.005f);
                const Vec3 dir = normalize3(base);
                if (dot3(dir, viewDir) < -0.05f) continue;
                const float h = 0.06f + static_cast<float>(std::clamp(std::abs(it.values[2]) / maxVal, 0.0, 1.0)) * 0.42f;
                const Vec3 tip = dir * (R * 1.005f + h * ctx.animProgress);
                const zr::Color col = it.visualColor.value_or(sCol);
                const zr::Color border = util::liftColor(col, -0.25f);
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;

                // Orthonormal tangent basis on sphere surface for true 3D radial pillar
                const Vec3 refUp = std::abs(dir.y) < 0.92f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
                const Vec3 t1 = normalize3(cross3(refUp, dir)) * barRad;
                const Vec3 t2 = normalize3(cross3(dir, t1)) * barRad;
                const Vec3 b0 = base - t1 - t2, b1 = base + t1 - t2, b2 = base + t1 + t2, b3 = base - t1 + t2;
                const Vec3 u0 = tip - t1 - t2, u1 = tip + t1 - t2, u2 = tip + t1 + t2, u3 = tip - t1 + t2;
                const Vec3 bPts[4] = {b0, b1, b2, b3};
                const Vec3 uPts[4] = {u0, u1, u2, u3};
                const Vec3 sNormals[4] = {
                    normalize3(t2 * -1.0f), normalize3(t1), normalize3(t2), normalize3(t1 * -1.0f)
                };
                for (int k = 0; k < 4; ++k) {
                    const int kn = (k + 1) % 4;
                    scene.addPoly({bPts[k], bPts[kn], uPts[kn], uPts[k]},
                                  shadeBlinnPhong(col, sNormals[k], viewDir, shading, hi, light),
                                  border, 0.45f, 3, true, s->seriesIndex(), static_cast<int>(i),
                                  it.id, it.name, s->name(), it.values[2], col);
                }
                scene.addPoly({u0, u1, u2, u3},
                              shadeBlinnPhong(col, dir, viewDir, shading, hi, light),
                              border, 0.55f, 3, true, s->seriesIndex(), static_cast<int>(i),
                              it.id, it.name, s->name(), it.values[2], col);
            }
        }
    }

    scene.emitToStorage(ctx, "ec-globe-3d", 2);
}

void renderGeo3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.14f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const auto geo3dCompInit = ctx.ecModel.getComponent("geo3D", 0);
    Scene3DBuilder scene(cam, parseLight3D(geo3dCompInit.get()));

    // Find geo3D component or map3D series
    std::shared_ptr<SeriesModel> mapSeries;
    for (const auto& s : ctx.ecModel.series()) {
        if (s->visible && s->subType() == "map3D") {
            mapSeries = s;
            break;
        }
    }
    const auto geo3dComp = ctx.ecModel.getComponent("geo3D", 0);
    util::GeoMapData mapData;
    if (mapSeries) {
        util::GeoMapData inlineItems;
        for (const auto& it : mapSeries->data().items()) {
            if (it.rawItem.is_object() && it.rawItem.contains("geometry")) {
                auto parsed = util::parseGeoJson(it.rawItem["geometry"], it.name);
                for (auto& r : parsed.regions) {
                    if (r.name.empty()) r.name = it.name;
                    inlineItems.regions.push_back(std::move(r));
                }
            }
        }
        if (const auto* inlineGeo = mapSeries->getRaw("geoJson", true)) {
            mapData = util::parseGeoJson(*inlineGeo, "map3D");
        } else if (!inlineItems.regions.empty()) {
            mapData = std::move(inlineItems);
        } else if (const auto* reg = util::getRegisteredMap(mapSeries->getString("map", "", true))) {
            mapData = *reg;
        }
    }
    if (mapData.regions.empty() && geo3dComp) {
        if (const auto* inlineGeo = geo3dComp->getRaw("geoJson", true)) {
            mapData = util::parseGeoJson(*inlineGeo, geo3dComp->getString("map", "geo3D", true));
        } else if (const auto* reg = util::getRegisteredMap(geo3dComp->getString("map", "", true))) {
            mapData = *reg;
        }
    }
    if (mapData.regions.empty()) return;

    const float aspectScale = mapSeries
        ? std::clamp(mapSeries->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f)
        : (geo3dComp ? std::clamp(geo3dComp->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f) : 0.75f);
    const bool useMercator = (mapSeries && mapSeries->getString("projection", "", true) == "mercator") ||
                             (geo3dComp && geo3dComp->getString("projection", "", true) == "mercator");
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
    const float spanX = (std::max)(1e-4f, maxX - minX);
    const float spanZ = (std::max)(1e-4f, maxZ - minZ);
    const float mapScale = (std::min)(2.25f / spanX, 1.55f / spanZ);
    auto toWorld = [&](double lon, double lat, float y) -> Vec3 {
        const auto m = projGeo(lon, lat);
        return {(m.x - (minX + maxX) * 0.5f) * mapScale, y, (m.y - (minZ + maxZ) * 0.5f) * mapScale};
    };

    double maxV = 1.0;
    if (mapSeries) {
        for (const auto& it : mapSeries->data().items()) maxV = (std::max)(maxV, std::abs(it.primaryValue()));
    }
    const std::string shading = mapSeries ? mapSeries->getString("shading", "lambert", true) : "lambert";
    const float baseH = mapSeries ? mapSeries->getFloat("regionHeight", 0.14f, true) : 0.12f;
    const auto mapIs = mapSeries ? mapSeries->getModel("itemStyle")
        : (geo3dComp ? geo3dComp->getModel("itemStyle") : Model{});
    const zr::Color defaultRegionCol = mapIs.getColor("areaColor", true)
        .value_or(mapIs.getColor("color", true).value_or(util::parseColor("#cbd5e1").value()));
    const zr::Color mapBorderCol = mapIs.getColor("borderColor", true).value_or(zr::Color(0.25f, 0.30f, 0.38f, 0.65f));
    const auto mapLblM = mapSeries ? mapSeries->getModel("label")
        : (geo3dComp ? geo3dComp->getModel("label") : Model{});
    const bool showMapLbl = mapLblM.getBool("show", false, true);
    const zr::Color mapLblCol = mapLblM.getColor("color", true).value_or(ctx.ecModel.textColor());
    const float mapLblSz = mapLblM.getFloat("fontSize", 9.8f, true);
    std::optional<zr::Color> emphAreaCol;
    if (mapSeries) {
        const auto emphItem = mapSeries->getModel("emphasis").getModel("itemStyle");
        emphAreaCol = emphItem.getColor("areaColor", true);
        if (!emphAreaCol) emphAreaCol = emphItem.getColor("color", true);
    }

    for (std::size_t ri = 0; ri < mapData.regions.size(); ++ri) {
        const auto& r = mapData.regions[ri];
        double val = 0.0;
        bool hasSeriesMatch = false;
        std::string id = r.name;
        int dIdx = static_cast<int>(ri);
        zr::Color col = mapSeries ? defaultRegionCol : ctx.ecModel.getPaletteColor(ri);
        if (mapSeries) {
            for (std::size_t i = 0; i < mapSeries->data().count(); ++i) {
                const auto& it = mapSeries->data().item(i);
                if (util::matchGeoRegionName(r.name, it.name)) {
                    val = it.primaryValue();
                    id = it.id;
                    dIdx = static_cast<int>(i);
                    hasSeriesMatch = true;
                    col = it.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
                    break;
                }
            }
        }
        const bool hi = ctx.hovered && (ctx.hovered->id == id || util::matchGeoRegionName(r.name, ctx.hovered->name));
        const zr::Color drawCol = (hi && emphAreaCol) ? *emphAreaCol : col;
        const float h = (hasSeriesMatch
            ? (baseH * 0.45f + static_cast<float>(std::clamp(std::abs(val) / maxV, 0.0, 1.0)) * 0.34f)
            : (baseH * 0.45f)) * ctx.animProgress;

        for (const auto& poly : r.polygons) {
            if (poly.size() < 3) continue;
            std::vector<Vec3> topPts;
            topPts.reserve(poly.size());
            for (const auto& pt : poly) {
                const Vec3 wp = toWorld(pt.x, pt.y, h);
                if (topPts.empty() || std::hypot(wp.x - topPts.back().x, wp.z - topPts.back().z) > 1e-4f) {
                    topPts.push_back(wp);
                }
            }
            if (topPts.size() >= 2 && std::hypot(topPts.front().x - topPts.back().x, topPts.front().z - topPts.back().z) < 1e-4f) {
                topPts.pop_back();
            }
            if (topPts.size() < 3) continue;

            // Compute signed area in (x, z) so outward side normals always point outward
            float area2 = 0.0f;
            for (std::size_t k = 0; k < topPts.size(); ++k) {
                const auto& a = topPts[k];
                const auto& b = topPts[(k + 1) % topPts.size()];
                area2 += a.x * b.z - b.x * a.z;
            }
            const float windSign = area2 >= 0.0f ? 1.0f : -1.0f;

            if (scene.light.shadow && h > 0.02f) {
                const float shX = -scene.light.dir.x / (std::max)(0.35f, scene.light.dir.y) * h * 0.36f;
                const float shZ = -scene.light.dir.z / (std::max)(0.35f, scene.light.dir.y) * h * 0.36f;
                std::vector<Vec3> shPts;
                shPts.reserve(topPts.size());
                for (const auto& tp : topPts) shPts.push_back({tp.x + shX, 0.002f, tp.z + shZ});
                scene.addPoly(shPts, zr::Color(0.0f, 0.0f, 0.0f, 0.12f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }
            // Emit front-facing closed extruded side walls on layer 2 (back-face culled to avoid concave bleed)
            const std::size_t rn = topPts.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& a = topPts[k];
                const Vec3& b = topPts[(k + 1) % rn];
                const Vec3 e = b - a;
                const Vec3 n = normalize3({e.z * windSign, 0.0f, -e.x * windSign});
                if (dot3(n, scene.viewDir) <= 0.0f) continue;
                scene.addPoly({{a.x, 0.0f, a.z}, {b.x, 0.0f, b.z}, b, a},
                              shadeBlinnPhong(drawCol, n, scene.viewDir, shading, hi, scene.light),
                              util::liftColor(drawCol, -0.22f), 0.35f, 2,
                              true, mapSeries ? mapSeries->seriesIndex() : 0, dIdx, id, r.name,
                              mapSeries ? mapSeries->name() : r.name, val, drawCol);
            }
            // Emit top surface cap cleanly on layer 3 above side walls
            scene.addPoly(topPts, shadeBlinnPhong(drawCol, {0, 1, 0}, scene.viewDir, shading, hi, scene.light),
                          mapBorderCol, 0.55f, 3,
                          true, mapSeries ? mapSeries->seriesIndex() : 0, dIdx, id, r.name,
                          mapSeries ? mapSeries->name() : r.name, val, drawCol);
        }
        if (showMapLbl && !r.name.empty() && (hasSeriesMatch || mapData.regions.size() <= 40)) {
            const Vec3 ctr = toWorld(r.centroid.x, r.centroid.y, h + 0.055f);
            scene.labels.push_back({r.name, cam.project(ctr), mapLblCol, mapLblSz});
        }
    }

    // Elevated lines3D arcs (with optional animated effect pulses) over geo3D
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "lines3D") continue;
        const Option* rawData = s->getRaw("data", true);
        if (!rawData || !rawData->is_array()) continue;
        const zr::Color lineCol = s->getModel("lineStyle").getColor("color", true).value_or(s->data().seriesColor);
        const float lineW = s->getModel("lineStyle").getFloat("width", 2.0f, true);
        const auto eff = s->getModel("effect");
        const bool showEffect = eff.getBool("show", false, true);
        const float effSize = eff.getFloat("symbolSize", 6.5f, true);
        const zr::Color effCol = eff.getColor("color", true).value_or(util::liftColor(lineCol, 0.35f));
        for (std::size_t ri = 0; ri < rawData->size(); ++ri) {
            const auto& item = (*rawData)[ri];
            const Option* coords = item.is_array() ? &item
                : (item.is_object() && item.contains("coords") && item["coords"].is_array() ? &item["coords"] : nullptr);
            if (!coords || coords->size() < 2) continue;
            const Vec3 p0 = toWorld((*coords)[0][0].get<double>(), (*coords)[0][1].get<double>(), 0.22f);
            const Vec3 p1 = toWorld((*coords)[1][0].get<double>(), (*coords)[1][1].get<double>(), 0.22f);
            const Vec3 ctrl = (p0 + p1) * 0.5f + Vec3{0.0f, 0.55f, 0.0f};
            auto evalArc = [&](float t) -> Vec3 {
                const float u = 1.0f - t;
                return p0 * (u * u) + ctrl * (2.0f * u * t) + p1 * (t * t);
            };
            const std::string routeName = item.is_object()
                ? item.value("name", "Route " + std::to_string(ri + 1))
                : ("Route " + std::to_string(ri + 1));
            const std::string routeId = s->name() + "_geo_route_" + std::to_string(ri);
            const double routeVal = (item.is_object() && item.contains("value") && item["value"].is_number())
                ? item["value"].get<double>() : 1.0;
            constexpr int kSegs = 14;
            Vec3 prev = p0;
            for (int k = 1; k <= kSegs; ++k) {
                const Vec3 cur = evalArc(static_cast<float>(k) / static_cast<float>(kSegs));
                scene.addLine(prev, cur, lineCol, lineW, 3, true,
                              s->seriesIndex(), static_cast<int>(ri), routeId, routeName,
                              s->name(), routeVal, lineCol);
                prev = cur;
            }
            if (showEffect) {
                const float headT = std::fmod(v3.effectPhase + static_cast<float>(ri) * 0.23f, 1.0f);
                scene.addSphere(evalArc(headT), effSize * 0.5f, effCol, 4, false, -1, -1, "", "", "", 0.0);
            }
        }
    }

    scene.emitToStorage(ctx, "ec-geo-3d", 2);
}

void renderCartesian3DScene(RenderContext& ctx) {
    // Collect cartesian3D series
    std::vector<std::shared_ptr<SeriesModel>> s3d;
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        const auto& t = s->subType();
        if (t == "bar3D" || t == "scatter3D" || t == "line3D" || t == "surface" ||
            t == "voxel3D" || t == "heatmap3D") {
            if (s->coordinateSystem() == "cartesian3D" || !s->has("coordinateSystem", true)) {
                s3d.push_back(s);
            }
        }
    }
    if (s3d.empty() && !ctx.ecModel.getComponent("grid3D", 0)) return;

    // Pre-generate equation & parametric surface points (so extents and rendering share the exact same grid)
    std::map<int, std::vector<GeneratedPoint3D>> eqSurfaces;
    std::map<int, ParametricSurfaceGrid> paramSurfaces;
    for (const auto& s : s3d) {
        if (s->subType() == "surface") {
            if (s->getBool("parametric", false, true) || s->has("parametricEquation", true)) {
                paramSurfaces[s->seriesIndex()] = generateParametricSurfaceGrid(*s);
            } else if (s->data().empty() && s->has("equation", true)) {
                eqSurfaces[s->seriesIndex()] = generateEquationSurfacePoints(*s);
            }
        }
    }

    // Precompute stacked bar3D cumulative sums per (stackName, cellX, cellY)
    struct StackCellKey {
        std::string stack;
        long long ix = 0;
        long long iy = 0;
        bool operator<(const StackCellKey& o) const {
            if (stack != o.stack) return stack < o.stack;
            if (ix != o.ix) return ix < o.ix;
            return iy < o.iy;
        }
    };
    struct StackedBarSpan { double base = 0.0; double top = 0.0; };
    std::map<std::pair<int, std::size_t>, StackedBarSpan> bar3dStacks;
    double maxStackedZ = -1e300;
    {
        std::map<StackCellKey, std::pair<double, double>> accum; // (negSum, posSum)
        for (const auto& s : s3d) {
            if (s->subType() != "bar3D" || s->stack().empty()) continue;
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                StackCellKey key{s->stack(), std::llround(it.values[0] * 100.0), std::llround(it.values[1] * 100.0)};
                auto& [negS, posS] = accum[key];
                const double vz = it.values[2];
                StackedBarSpan sp;
                if (vz < 0.0) { sp.base = negS; negS += vz; sp.top = negS; }
                else { sp.base = posS; posS += vz; sp.top = posS; }
                bar3dStacks[{s->seriesIndex(), i}] = sp;
                maxStackedZ = (std::max)(maxStackedZ, sp.top);
            }
        }
    }

    auto initAxis3D = [&](const std::string& mainType, std::size_t dimIdx) -> Axis3DInfo {
        Axis3DInfo info;
        auto comp = ctx.ecModel.getComponent(mainType, 0);
        if (comp) {
            info.name = comp->getString("name", "", true);
            info.isLog = (comp->getString("type", "", true) == "log");
            info.logBase = (std::max)(1.1, comp->getNumber("logBase", 10.0, true));
            info.inverse = comp->getBool("inverse", false, true);
            info.splitNumber = std::clamp(comp->getInt("splitNumber", 4, true), 2, 10);
            const auto lblM = comp->getModel("axisLabel");
            info.showLabels = lblM.getBool("show", true, true);
            info.labelFormatter = lblM.getString("formatter", "", true);
            info.showSplitLine = comp->getModel("splitLine").getBool("show", true, true);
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
            for (const auto& s : s3d) {
                for (const auto& it : s->data().items()) {
                    if (it.filteredOut || it.values.size() <= dimIdx) continue;
                    const double v = it.values[dimIdx];
                    if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                        lo = (std::min)(lo, v);
                        hi = (std::max)(hi, v);
                    }
                }
                if (auto eqIt = eqSurfaces.find(s->seriesIndex()); eqIt != eqSurfaces.end()) {
                    for (const auto& pt : eqIt->second) {
                        const double v = (dimIdx == 0) ? pt.x : (dimIdx == 1 ? pt.y : pt.z);
                        if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                            lo = (std::min)(lo, v);
                            hi = (std::max)(hi, v);
                        }
                    }
                }
                if (auto pIt = paramSurfaces.find(s->seriesIndex()); pIt != paramSurfaces.end()) {
                    for (const auto& pt : pIt->second.pts) {
                        const double v = (dimIdx == 0) ? pt.x : (dimIdx == 1 ? pt.y : pt.z);
                        if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                            lo = (std::min)(lo, v);
                            hi = (std::max)(hi, v);
                        }
                    }
                }
            }
            if (dimIdx == 2 && maxStackedZ > -1e200) {
                hi = (std::max)(hi, maxStackedZ);
            }
            if (lo > hi) { lo = info.isLog ? 1.0 : 0.0; hi = 100.0; }
            if (dimIdx == 2 && !info.isLog) {
                // Include 0 baseline for linear bar3D height axis
                for (const auto& s : s3d) {
                    if (s->subType() == "bar3D") { lo = (std::min)(lo, 0.0); break; }
                }
            }
            if (comp) {
                if (const auto* mn = comp->getRaw("min", true); mn && mn->is_number()) lo = mn->get<double>();
                if (const auto* mx = comp->getRaw("max", true); mx && mx->is_number()) hi = mx->get<double>();
            }
            if (info.isLog) {
                lo = (std::max)(1e-6, lo);
                if (hi <= lo) hi = lo * info.logBase;
            } else if (hi <= lo) {
                hi = lo + 1.0;
            }
            info.minVal = lo;
            info.maxVal = hi;
        }
        return info;
    };

    Axis3DInfo axX = initAxis3D("xAxis3D", 0);
    const Axis3DInfo axY = initAxis3D("yAxis3D", 1); // ECharts-GL Y = depth
    const Axis3DInfo axZ = initAxis3D("zAxis3D", 2); // ECharts-GL Z = vertical up

    // Optional dataZoom X-axis slicing on grid3D
    double zoomXStart = 0.0, zoomXEnd = 100.0;
    bool hasZoomX = false;
    if (!ctx.ecModel.zoomWindows().empty()) {
        const auto& zw = ctx.ecModel.zoomWindows()[0];
        if (zw.start > 0.01 || zw.end < 99.99) {
            zoomXStart = zw.start;
            zoomXEnd = zw.end;
            hasZoomX = true;
            if (!axX.isCategory && !axX.isLog) {
                const double span = axX.maxVal - axX.minVal;
                const double lo = axX.minVal + span * (zoomXStart / 100.0);
                const double hi = axX.minVal + span * (zoomXEnd / 100.0);
                axX.minVal = lo;
                axX.maxVal = (hi > lo) ? hi : (lo + 1e-3);
            }
        }
    }
    auto inZoomX = [&](double vx) -> bool {
        if (!hasZoomX) return true;
        if (axX.isCategory) {
            const double cnt = (std::max)(1.0, static_cast<double>(axX.categories.size()));
            const double pct = ((vx + 0.5) / cnt) * 100.0;
            return pct >= zoomXStart - 1e-4 && pct <= zoomXEnd + 1e-4;
        }
        return vx >= axX.minVal - 1e-6 && vx <= axX.maxVal + 1e-6;
    };

    const auto& v3 = ctx.ecModel.view3DState();
    const auto grid3d = ctx.ecModel.getComponent("grid3D", 0);
    const float boxW = grid3d ? std::clamp(grid3d->getFloat("boxWidth", 100.0f, true) / 52.0f, 1.0f, 2.8f) : 1.92f;
    const float boxD = grid3d ? std::clamp(grid3d->getFloat("boxDepth", 80.0f, true) / 52.0f, 0.8f, 2.4f) : 1.54f;
    const float boxH = grid3d ? std::clamp(grid3d->getFloat("boxHeight", 68.0f, true) / 52.0f, 0.7f, 2.0f) : 1.28f;

    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, boxH * 0.42f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(grid3d.get());
    Scene3DBuilder scene(cam, light);

    const float hx = boxW * 0.5f;
    const float hz = boxD * 0.5f;

    // 1. Adaptive 3D stage box (floor + back walls away from camera so data is never occluded)
    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    const zr::Color labelCol = ctx.ecModel.axisLabelColor();
    const zr::Color splitCol = util::withAlpha(ctx.ecModel.splitLineColor(), 0.72f);

    // Floor plane (y = 0)
    scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                  util::withAlpha(axisCol, 0.06f), util::withAlpha(axisCol, 0.32f), 1.0f, 0);

    const float backZ = (scene.viewDir.z >= 0.0f) ? -hz : hz;
    const float frontZ = -backZ;
    const float backX = (scene.viewDir.x >= 0.0f) ? -hx : hx;
    const float frontX = -backX;

    // Back-Z wall & Back-X wall
    scene.addPoly({{-hx, 0, backZ}, {hx, 0, backZ}, {hx, boxH, backZ}, {-hx, boxH, backZ}},
                  util::withAlpha(axisCol, 0.03f), util::withAlpha(axisCol, 0.25f), 0.9f, 0);
    scene.addPoly({{backX, 0, -hz}, {backX, 0, hz}, {backX, boxH, hz}, {backX, boxH, -hz}},
                  util::withAlpha(axisCol, 0.04f), util::withAlpha(axisCol, 0.25f), 0.9f, 0);

    // Optional grid3D.splitArea alternating floor & back-wall bands
    const bool showSplitArea = (grid3d && grid3d->getModel("splitArea").getBool("show", false, true)) ||
        (ctx.ecModel.getComponent("xAxis3D", 0) &&
         ctx.ecModel.getComponent("xAxis3D", 0)->getModel("splitArea").getBool("show", false, true));
    if (showSplitArea) {
        constexpr int kBands = 4;
        for (int ix = 0; ix < kBands; ++ix) {
            const float x0 = -hx + boxW * static_cast<float>(ix) / static_cast<float>(kBands);
            const float x1 = -hx + boxW * static_cast<float>(ix + 1) / static_cast<float>(kBands);
            for (int iz = 0; iz < kBands; ++iz) {
                if ((ix + iz) % 2 != 0) continue;
                const float z0 = -hz + boxD * static_cast<float>(iz) / static_cast<float>(kBands);
                const float z1 = -hz + boxD * static_cast<float>(iz + 1) / static_cast<float>(kBands);
                scene.addPoly({{x0, 0.001f, z0}, {x1, 0.001f, z0}, {x1, 0.001f, z1}, {x0, 0.001f, z1}},
                              util::withAlpha(axisCol, 0.055f), zr::Color(0, 0, 0, 0), 0.0f, 0);
            }
            if (ix % 2 == 0) {
                scene.addPoly({{x0, 0, backZ}, {x1, 0, backZ}, {x1, boxH, backZ}, {x0, boxH, backZ}},
                              util::withAlpha(axisCol, 0.035f), zr::Color(0, 0, 0, 0), 0.0f, 0);
            }
        }
    }

    // Grid split lines & tick labels
    const int zSplits = axZ.splitNumber;
    for (int i = 0; i <= zSplits; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(zSplits);
        const float yH = t * boxH;
        if (axZ.showSplitLine) {
            scene.addLine({-hx, yH, backZ}, {hx, yH, backZ}, splitCol, 0.8f, 1);
            scene.addLine({backX, yH, -hz}, {backX, yH, hz}, splitCol, 0.8f, 1);
        }
        if (axZ.showLabels) {
            const double zVal = axZ.tickValue(t);
            const auto lp = cam.project({backX + (backX < 0 ? -0.10f : 0.10f), yH, frontZ});
            const std::string txt = axZ.formatTick(util::formatNumber(zVal, axZ.isLog && zVal >= 10.0 ? 0 : 1));
            scene.labels.push_back({txt, lp, labelCol, 9.8f,
                                    backX < 0 ? zr::TextAlign::Right : zr::TextAlign::Left});
        }
    }

    const int xSteps = axX.isCategory ? static_cast<int>(axX.categories.size()) : axX.splitNumber;
    for (int i = 0; i <= xSteps; ++i) {
        if (axX.isCategory && i == xSteps) break;
        const float rawT = axX.isCategory
            ? ((static_cast<float>(i) + 0.5f) / static_cast<float>((std::max)(1, xSteps)))
            : (static_cast<float>(i) / static_cast<float>(axX.splitNumber));
        const float t = (axX.isCategory && axX.inverse) ? (1.0f - rawT) : rawT;
        const float wx = -hx + t * boxW;
        if (axX.showSplitLine) {
            scene.addLine({wx, 0, -hz}, {wx, 0, hz}, splitCol, 0.8f, 1);
            scene.addLine({wx, 0, backZ}, {wx, boxH, backZ}, util::withAlpha(splitCol, 0.5f), 0.7f, 1);
        }
        if (axX.showLabels) {
            const std::string rawTxt = axX.isCategory
                ? axX.categories[static_cast<std::size_t>(i)]
                : util::formatNumber(axX.tickValue(t), 1);
            const auto lp = cam.project({wx, -0.06f, frontZ + (frontZ > 0 ? 0.12f : -0.12f)});
            scene.labels.push_back({axX.formatTick(rawTxt), lp, labelCol, 9.8f, zr::TextAlign::Center});
        }
    }

    const int ySteps = axY.isCategory ? static_cast<int>(axY.categories.size()) : axY.splitNumber;
    for (int i = 0; i <= ySteps; ++i) {
        if (axY.isCategory && i == ySteps) break;
        const float rawT = axY.isCategory
            ? ((static_cast<float>(i) + 0.5f) / static_cast<float>((std::max)(1, ySteps)))
            : (static_cast<float>(i) / static_cast<float>(axY.splitNumber));
        const float t = (axY.isCategory && axY.inverse) ? (1.0f - rawT) : rawT;
        const float wz = -hz + t * boxD;
        if (axY.showSplitLine) {
            scene.addLine({-hx, 0, wz}, {hx, 0, wz}, splitCol, 0.8f, 1);
            scene.addLine({backX, 0, wz}, {backX, boxH, wz}, util::withAlpha(splitCol, 0.5f), 0.7f, 1);
        }
        if (axY.showLabels) {
            const std::string rawTxt = axY.isCategory
                ? axY.categories[static_cast<std::size_t>(i)]
                : util::formatNumber(axY.tickValue(t), 1);
            const auto lp = cam.project({frontX + (frontX > 0 ? 0.14f : -0.14f), -0.06f, wz});
            scene.labels.push_back({axY.formatTick(rawTxt), lp, labelCol, 9.8f,
                                    frontX > 0 ? zr::TextAlign::Left : zr::TextAlign::Right});
        }
    }

    // Optional axis names
    if (!axX.name.empty()) {
        scene.labels.push_back({axX.name, cam.project({0.0f, -0.18f, frontZ + (frontZ > 0 ? 0.24f : -0.24f)}), labelCol, 11.0f});
    }
    if (!axY.name.empty()) {
        scene.labels.push_back({axY.name, cam.project({frontX + (frontX > 0 ? 0.28f : -0.28f), -0.18f, 0.0f}), labelCol, 11.0f});
    }
    if (!axZ.name.empty()) {
        scene.labels.push_back({axZ.name, cam.project({backX, boxH + 0.14f, frontZ}), labelCol, 11.0f});
    }

    const bool hasVisualMap = !ctx.ecModel.getComponents("visualMap").empty();
    std::optional<Vec3> hoveredWorldPos;
    zr::Color hoveredColor = ctx.ecModel.axisLineColor();

    auto mapPoint = [&](double vx, double vy, double vz, bool onBand) -> Vec3 {
        const float nx = axX.normalize(vx, onBand);
        const float ny = axY.normalize(vy, onBand);
        const float nz = axZ.normalize(vz, false);
        return {-hx + nx * boxW, nz * boxH * ctx.animProgress, -hz + ny * boxD};
    };

    // 2. Render each cartesian3D series into the unified depth-sorted scene
    for (const auto& s : s3d) {
        const auto& st = s->subType();
        const std::string shading = s->getString("shading", "lambert", true);
        const zr::Color sCol = s->data().seriesColor;

        if (st == "bar3D") {
            const float cellX = boxW / static_cast<float>((std::max)(1, xSteps));
            const float cellZ = boxD / static_cast<float>((std::max)(1, ySteps));
            const float halfW = (std::min)(0.16f, cellX * 0.34f);
            const float halfD = (std::min)(0.16f, cellZ * 0.34f);
            const float bevelSize = s->getFloat("bevelSize", 0.0f, true);
            const std::string barShape = s->getString("shape", "box", true);
            const float minHWorld = std::clamp(s->getFloat("minHeight", 0.0f, true) * 0.015f, 0.0f, 0.35f);
            const auto barLblM = s->getModel("label");
            const bool showBarLbl = barLblM.getBool("show", false, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                double baseZ = axZ.isLog ? axZ.minVal : 0.0, topZ = vz;
                if (auto stIt = bar3dStacks.find({s->seriesIndex(), i}); stIt != bar3dStacks.end()) {
                    baseZ = stIt->second.base;
                    topZ = stIt->second.top;
                }
                const Vec3 baseP = mapPoint(vx, vy, baseZ, axX.isCategory || axY.isCategory);
                const Vec3 topP = mapPoint(vx, vy, topZ, axX.isCategory || axY.isCategory);
                const float yBase = baseP.y;
                const float yTop = (std::max)(yBase + (std::max)(0.02f, minHWorld), topP.y);
                const zr::Color col = hasVisualMap && it.visualColor
                    ? *it.visualColor
                    : (!s->stack().empty()
                        ? sCol
                        : (it.visualColor.value_or(defaultHeightColor(axZ.normalize(vz, false)))));
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = Vec3{topP.x, yTop, topP.z};
                    hoveredColor = col;
                }
                std::string dispName = it.name;
                if (dispName.empty()) {
                    const std::string xStr = (axX.isCategory && vx >= 0 && static_cast<std::size_t>(vx) < axX.categories.size())
                        ? axX.categories[static_cast<std::size_t>(vx)] : util::formatNumber(vx, 1);
                    const std::string yStr = (axY.isCategory && vy >= 0 && static_cast<std::size_t>(vy) < axY.categories.size())
                        ? axY.categories[static_cast<std::size_t>(vy)] : util::formatNumber(vy, 1);
                    dispName = xStr + ", " + yStr;
                }
                if (light.shadow && yTop > 0.02f) {
                    const float shX = -light.dir.x / (std::max)(0.35f, light.dir.y) * (yTop - yBase) * 0.45f;
                    const float shZ = -light.dir.z / (std::max)(0.35f, light.dir.y) * (yTop - yBase) * 0.45f;
                    scene.addPoly(
                        {{topP.x - halfW + shX, 0.002f, topP.z - halfD + shZ},
                         {topP.x + halfW + shX, 0.002f, topP.z - halfD + shZ},
                         {topP.x + halfW + shX, 0.002f, topP.z + halfD + shZ},
                         {topP.x - halfW + shX, 0.002f, topP.z + halfD + shZ}},
                        zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
                }
                if (barShape == "cylinder" || barShape == "hex" || barShape == "hexagon" ||
                    barShape == "cone" || barShape == "pyramid") {
                    scene.addColumnShape(barShape, topP.x, topP.z, halfW, halfD, yBase, yTop,
                                         col, shading, hi, s->seriesIndex(), static_cast<int>(i),
                                         it.id, dispName, s->name(), vz);
                } else {
                    scene.addPrism(topP.x - halfW, topP.x + halfW, yBase, yTop,
                                   topP.z - halfD, topP.z + halfD, col, shading, hi,
                                   s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), vz, bevelSize);
                }
                if (showBarLbl) {
                    const auto lp = cam.project({topP.x, yTop + 0.05f, topP.z});
                    scene.labels.push_back({util::formatNumber(vz, 0), lp,
                                            barLblM.getColor("color", true).value_or(ctx.ecModel.textColor()),
                                            barLblM.getFloat("fontSize", 9.5f, true)});
                }
            }
        } else if (st == "scatter3D") {
            const float defSz = s->getFloat("symbolSize", 10.0f, true);
            const std::string symType = s->getString("symbol", "sphere", true);
            const bool dropLines = s->getBool("dropLines", true, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                const Vec3 p = mapPoint(vx, vy, vz, false);
                const zr::Color col = it.visualColor.value_or(sCol);
                float sz = it.visualSize.value_or(defSz);
                if (it.values.size() >= 4 && std::isfinite(it.values[3]) && !it.visualSize) {
                    sz = std::clamp(static_cast<float>(it.values[3]) * 0.45f, 5.0f, 20.0f);
                }
                if (dropLines) {
                    scene.addLine({p.x, 0.0f, p.z}, p, util::withAlpha(col, 0.35f), 0.9f, 2);
                }
                if (light.shadow) {
                    const float sr = 0.055f;
                    scene.addPoly(
                        {{p.x - sr, 0.002f, p.z - sr}, {p.x + sr, 0.002f, p.z - sr},
                         {p.x + sr, 0.002f, p.z + sr}, {p.x - sr, 0.002f, p.z + sr}},
                        zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
                }
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = p;
                    hoveredColor = col;
                }
                scene.addScatterGlyph(symType, p, sz, col, shading, hi, 3,
                                      s->seriesIndex(), static_cast<int>(i),
                                      it.id, it.name, s->name(), vz);
            }
        } else if (st == "line3D") {
            const auto ls = s->getModel("lineStyle");
            const float lineW = ls.getFloat("width", 2.2f, true);
            const zr::Color baseCol = ls.getColor("color", true).value_or(sCol);
            bool smooth3D = false;
            if (const Option* sm = s->getRaw("smooth", true)) {
                if (sm->is_boolean()) smooth3D = sm->get<bool>();
                else if (sm->is_number()) smooth3D = sm->get<double>() > 0.0;
            }
            const bool hasAreaStyle = s->has("areaStyle", true) || s->getBool("ribbon", false, true);
            const float areaAlpha = hasAreaStyle
                ? std::clamp(s->getModel("areaStyle").getFloat("opacity", 0.26f, true), 0.05f, 0.85f)
                : 0.0f;

            struct LinePt3D {
                Vec3 p;
                zr::Color col;
                int dataIdx = 0;
                std::string id;
                std::string name;
                double vz = 0.0;
            };
            std::vector<LinePt3D> pts;
            const std::size_t cnt = s->data().count();
            pts.reserve(cnt);
            for (std::size_t i = 0; i < cnt; ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                const Vec3 cur = mapPoint(vx, vy, vz, false);
                const zr::Color col = hasVisualMap && it.visualColor ? *it.visualColor : baseCol;
                pts.push_back({cur, col, static_cast<int>(i), it.id, it.name, vz});
            }

            auto emitSegment = [&](Vec3 a, Vec3 b, zr::Color col) {
                scene.addLine(a, b, col, lineW, 3);
                if (hasAreaStyle && areaAlpha > 0.0f) {
                    const Vec3 e = b - a;
                    const Vec3 n = normalize3({e.z, 0.0f, -e.x});
                    const zr::Color shaded = shadeBlinnPhong(col, n, scene.viewDir, shading, false, light);
                    scene.addPoly({a, b, {b.x, 0.0f, b.z}, {a.x, 0.0f, a.z}},
                                  util::withAlpha(shaded, areaAlpha), zr::Color(0, 0, 0, 0), 0.0f, 2);
                }
            };

            if (smooth3D && pts.size() >= 3) {
                auto catmull = [](Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) -> Vec3 {
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    return (p1 * 2.0f + (p2 - p0) * t +
                            (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
                            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
                };
                constexpr int kSub = 4;
                for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                    const Vec3 p0 = pts[i > 0 ? i - 1 : 0].p;
                    const Vec3 p1 = pts[i].p;
                    const Vec3 p2 = pts[i + 1].p;
                    const Vec3 p3 = pts[i + 2 < pts.size() ? i + 2 : pts.size() - 1].p;
                    Vec3 prev = p1;
                    for (int k = 1; k <= kSub; ++k) {
                        const float t = static_cast<float>(k) / static_cast<float>(kSub);
                        const Vec3 cur = catmull(p0, p1, p2, p3, t);
                        emitSegment(prev, cur, util::lerpColor(pts[i].col, pts[i + 1].col, t));
                        prev = cur;
                    }
                }
            } else {
                for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                    emitSegment(pts[i].p, pts[i + 1].p, pts[i + 1].col);
                }
            }

            const std::size_t markerStride = pts.size() > 40 ? (pts.size() / 24) : 1;
            for (std::size_t i = 0; i < pts.size(); ++i) {
                if (i % markerStride == 0 || i + 1 == pts.size()) {
                    if (ctx.hovered && ctx.hovered->id == pts[i].id) {
                        hoveredWorldPos = pts[i].p;
                        hoveredColor = pts[i].col;
                    }
                    scene.addSphere(pts[i].p, 3.0f, pts[i].col, 3, true, s->seriesIndex(), pts[i].dataIdx,
                                    pts[i].id, pts[i].name, s->name(), pts[i].vz);
                }
            }
        } else if (st == "surface") {
            // Optional visualMap for equation/parametric surface coloring
            std::optional<visual::VisualMapping> eqVisualMap;
            if (hasVisualMap) {
                if (auto vm = ctx.ecModel.getComponent("visualMap", 0)) {
                    visual::VisualMapping m;
                    m.initFromModel(*vm, ctx.ecModel);
                    eqVisualMap = std::move(m);
                }
            }
            const auto wfModel = s->getModel("wireframe");
            const bool showWire = wfModel.getBool("show", true, true);
            const zr::Color wireCol = wfModel.getModel("lineStyle").getColor("color", true)
                .value_or(zr::Color(0.15f, 0.18f, 0.24f, 0.35f));

            bool showGroundProj = false;
            float groundProjAlpha = 0.42f;
            if (const Option* gp = s->getRaw("groundProjection", true)) {
                if (gp->is_boolean()) showGroundProj = gp->get<bool>();
                else if (gp->is_object()) {
                    showGroundProj = gp->value("show", true);
                    groundProjAlpha = std::clamp(gp->value("opacity", 0.42f), 0.1f, 0.9f);
                }
            }
            if (!showGroundProj) {
                if (const Option* ct = s->getRaw("contour", true)) {
                    if (ct->is_boolean()) showGroundProj = ct->get<bool>();
                    else if (ct->is_object()) {
                        showGroundProj = ct->value("show", true);
                        groundProjAlpha = std::clamp(ct->value("opacity", 0.42f), 0.1f, 0.9f);
                    }
                }
            }

            // Parametric 3D surface (u, v) -> (x, y, z): renders directly from (nu x nv) grid
            if (auto pIt = paramSurfaces.find(s->seriesIndex()); pIt != paramSurfaces.end() &&
                pIt->second.nu >= 2 && pIt->second.nv >= 2) {
                const auto& pg = pIt->second;
                auto at = [&](int iu, int iv) -> const GeneratedPoint3D& {
                    return pg.pts[static_cast<std::size_t>(iv * pg.nu + iu)];
                };
                for (int iv = 0; iv + 1 < pg.nv; ++iv) {
                    for (int iu = 0; iu + 1 < pg.nu; ++iu) {
                        const auto& a = at(iu, iv);
                        const auto& b = at(iu + 1, iv);
                        const auto& c = at(iu + 1, iv + 1);
                        const auto& d = at(iu, iv + 1);
                        const Vec3 wa = mapPoint(a.x, a.y, a.z, false);
                        const Vec3 wb = mapPoint(b.x, b.y, b.z, false);
                        const Vec3 wc = mapPoint(c.x, c.y, c.z, false);
                        const Vec3 wd = mapPoint(d.x, d.y, d.z, false);
                        const Vec3 n = normalize3(cross3(wb - wa, wd - wa));
                        const double avgZ = (a.z + b.z + c.z + d.z) * 0.25;
                        const zr::Color col = eqVisualMap
                            ? eqVisualMap->mapColor(avgZ)
                            : defaultHeightColor(axZ.normalize(avgZ, false));
                        const int flatIdx = iv * pg.nu + iu;
                        const std::string pid = "uv_" + std::to_string(iu) + "_" + std::to_string(iv);
                        const bool hi = ctx.hovered && ctx.hovered->id == pid;
                        if (hi) {
                            hoveredWorldPos = (wa + wb + wc + wd) * 0.25f;
                            hoveredColor = col;
                        }
                        if (showGroundProj) {
                            scene.addPoly(
                                {{wa.x, 0.005f, wa.z}, {wb.x, 0.005f, wb.z},
                                 {wc.x, 0.005f, wc.z}, {wd.x, 0.005f, wd.z}},
                                util::withAlpha(col, groundProjAlpha),
                                util::withAlpha(col, groundProjAlpha * 0.6f), 0.4f, 1);
                        }
                        scene.addPoly(
                            {wa, wb, wc, wd},
                            shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                            showWire ? wireCol : zr::Color(0, 0, 0, 0),
                            showWire ? 0.6f : 0.0f,
                            2, true, s->seriesIndex(), flatIdx, pid, pid, s->name(), avgZ, col);
                    }
                }
                continue;
            }

            // Organize [x, y, z] grid samples into a 2D mesh (unique sorted X and Y keys)
            struct Sample3D {
                int dataIdx = 0;
                double vx = 0.0, vy = 0.0, vz = 0.0;
                Vec3 world;
                zr::Color col;
                std::string id;
            };
            std::vector<double> xs, ys;
            std::map<std::pair<int, int>, Sample3D> gridMap;
            std::vector<Sample3D> rawSamples;

            if (auto eqIt = eqSurfaces.find(s->seriesIndex()); eqIt != eqSurfaces.end()) {
                const auto& pts = eqIt->second;
                for (std::size_t i = 0; i < pts.size(); ++i) {
                    const double vx = pts[i].x, vy = pts[i].y, vz = pts[i].z;
                    xs.push_back(vx);
                    ys.push_back(vy);
                    const zr::Color col = eqVisualMap
                        ? eqVisualMap->mapColor(vz)
                        : defaultHeightColor(axZ.normalize(vz, false));
                    const std::string pid = util::formatNumber(vx, 1) + "," + util::formatNumber(vy, 1);
                    rawSamples.push_back({static_cast<int>(i), vx, vy, vz, mapPoint(vx, vy, vz, false), col, pid});
                }
            } else {
                for (std::size_t i = 0; i < s->data().count(); ++i) {
                    const auto& it = s->data().item(i);
                    if (it.filteredOut || it.values.size() < 3) continue;
                    const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                    if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) continue;
                    xs.push_back(vx);
                    ys.push_back(vy);
                    const zr::Color col = hasVisualMap && it.visualColor
                        ? *it.visualColor
                        : defaultHeightColor(axZ.normalize(vz, false));
                    rawSamples.push_back({static_cast<int>(i), vx, vy, vz, mapPoint(vx, vy, vz, false), col, it.id});
                }
            }
            auto dedupSorted = [](std::vector<double>& v) {
                std::sort(v.begin(), v.end());
                std::vector<double> out;
                for (double x : v) {
                    if (out.empty() || std::abs(x - out.back()) > 1e-6) out.push_back(x);
                }
                v = std::move(out);
            };
            dedupSorted(xs);
            dedupSorted(ys);

            auto findNearest = [](const std::vector<double>& arr, double v) -> int {
                auto it = std::lower_bound(arr.begin(), arr.end(), v - 1e-6);
                if (it == arr.end()) return static_cast<int>(arr.size()) - 1;
                return static_cast<int>(it - arr.begin());
            };
            for (const auto& sp : rawSamples) {
                gridMap[{findNearest(xs, sp.vx), findNearest(ys, sp.vy)}] = sp;
            }

            for (int ix = 0; ix + 1 < static_cast<int>(xs.size()); ++ix) {
                for (int iy = 0; iy + 1 < static_cast<int>(ys.size()); ++iy) {
                    auto i00 = gridMap.find({ix, iy});
                    auto i10 = gridMap.find({ix + 1, iy});
                    auto i11 = gridMap.find({ix + 1, iy + 1});
                    auto i01 = gridMap.find({ix, iy + 1});
                    if (i00 == gridMap.end() || i10 == gridMap.end() ||
                        i11 == gridMap.end() || i01 == gridMap.end()) continue;
                    const auto& p00 = i00->second;
                    const auto& p10 = i10->second;
                    const auto& p11 = i11->second;
                    const auto& p01 = i01->second;
                    const Vec3 n = normalize3(cross3(p10.world - p00.world, p01.world - p00.world));
                    const double avgZ = (p00.vz + p10.vz + p11.vz + p01.vz) * 0.25;
                    const zr::Color avgCol = util::lerpColor(
                        util::lerpColor(p00.col, p10.col, 0.5f),
                        util::lerpColor(p01.col, p11.col, 0.5f), 0.5f);
                    const bool hi = ctx.hovered && ctx.hovered->id == p00.id;
                    if (hi) {
                        hoveredWorldPos = (p00.world + p10.world + p11.world + p01.world) * 0.25f;
                        hoveredColor = avgCol;
                    }
                    if (showGroundProj) {
                        scene.addPoly(
                            {{p00.world.x, 0.005f, p00.world.z}, {p10.world.x, 0.005f, p10.world.z},
                             {p11.world.x, 0.005f, p11.world.z}, {p01.world.x, 0.005f, p01.world.z}},
                            util::withAlpha(avgCol, groundProjAlpha),
                            util::withAlpha(avgCol, groundProjAlpha * 0.55f), 0.4f, 1);
                    }
                    scene.addPoly(
                        {p00.world, p10.world, p11.world, p01.world},
                        shadeBlinnPhong(avgCol, n, scene.viewDir, shading, hi, light),
                        showWire ? wireCol : zr::Color(0, 0, 0, 0),
                        showWire ? 0.65f : 0.0f,
                        2, true, s->seriesIndex(), p00.dataIdx, p00.id, p00.id, s->name(), avgZ, avgCol);
                }
            }
        } else if (st == "voxel3D" || st == "heatmap3D") {
            std::optional<visual::VisualMapping> voxelVm;
            if (hasVisualMap) {
                if (auto vm = ctx.ecModel.getComponent("visualMap", 0)) {
                    visual::VisualMapping m;
                    m.initFromModel(*vm, ctx.ecModel);
                    voxelVm = std::move(m);
                }
            }
            double minInt = 1e300, maxInt = -1e300;
            for (const auto& it : s->data().items()) {
                if (it.filteredOut || it.values.size() < 3) continue;
                const double iv = it.values.size() >= 4 ? it.values[3] : it.values[2];
                if (std::isfinite(iv)) {
                    minInt = (std::min)(minInt, iv);
                    maxInt = (std::max)(maxInt, iv);
                }
            }
            if (minInt > maxInt) { minInt = 0.0; maxInt = 100.0; }
            const double spanInt = (std::max)(1e-6, maxInt - minInt);
            const bool hasThresh = s->has("threshold", true) || s->has("minValue", true);
            const double thresh = s->has("threshold", true)
                ? s->getNumber("threshold", -1e300, true)
                : s->getNumber("minValue", -1e300, true);
            const float voxelFrac = std::clamp(s->getFloat("voxelSize", 0.78f, true), 0.25f, 0.98f);
            const float voxelAlpha = std::clamp(s->getModel("itemStyle").getFloat("opacity", 0.86f, true), 0.18f, 1.0f);
            const float cellX = boxW / static_cast<float>((std::max)(2, xSteps));
            const float cellZ = boxD / static_cast<float>((std::max)(2, ySteps));
            const float cellY = boxH / static_cast<float>((std::max)(2, zSplits));
            const float rX = (std::min)(0.16f, cellX * 0.44f * voxelFrac);
            const float rZ = (std::min)(0.16f, cellZ * 0.44f * voxelFrac);
            const float rY = (std::min)(0.14f, cellY * 0.44f * voxelFrac);
            const bool onBand = axX.isCategory || axY.isCategory;

            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                const double iv = it.values.size() >= 4 ? it.values[3] : vz;
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !std::isfinite(iv)) continue;
                if (!inZoomX(vx)) continue;
                if (hasThresh && iv < thresh) continue;

                const float normI = static_cast<float>(std::clamp((iv - minInt) / spanInt, 0.0, 1.0));
                const Vec3 c = mapPoint(vx, vy, vz, onBand);
                const float scaleP = (0.72f + 0.28f * normI) * ctx.animProgress;
                const float rx = rX * scaleP, ry = rY * scaleP, rz = rZ * scaleP;
                const float cy = (std::max)(ry + 0.01f, c.y);
                const zr::Color rawCol = voxelVm
                    ? voxelVm->mapColor(iv)
                    : (it.visualColor.value_or(defaultHeightColor(normI)));
                const zr::Color col = util::withAlpha(rawCol, voxelAlpha);
                const zr::Color border = util::withAlpha(util::liftColor(rawCol, -0.25f), voxelAlpha);
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = Vec3{c.x, cy, c.z};
                    hoveredColor = rawCol;
                }
                const float x0 = c.x - rx, x1 = c.x + rx;
                const float y0 = cy - ry, y1 = cy + ry;
                const float z0 = c.z - rz, z1 = c.z + rz;
                const std::string dispName = it.name.empty()
                    ? ("(" + util::formatNumber(vx, 0) + "," + util::formatNumber(vy, 0) + "," + util::formatNumber(vz, 0) + ")")
                    : it.name;
                scene.addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}},
                              shadeBlinnPhong(col, {0, 1, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}},
                              shadeBlinnPhong(col, {0, -1, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}},
                              shadeBlinnPhong(col, {0, 0, 1}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}},
                              shadeBlinnPhong(col, {0, 0, -1}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}},
                              shadeBlinnPhong(col, {1, 0, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}},
                              shadeBlinnPhong(col, {-1, 0, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
            }
        }

        // 3D markPoint (type: max/min/average or explicit coord: [x, y, z])
        if (s->has("markPoint", true)) {
            const auto mpM = s->getModel("markPoint");
            const Option* mpData = mpM.getRaw("data", true);
            const zr::Color defCol = mpM.getModel("itemStyle").getColor("color", true).value_or(sCol);
            const bool onBand = (st == "bar3D") && (axX.isCategory || axY.isCategory);
            if (mpData && mpData->is_array()) {
                for (const auto& entry : *mpData) {
                    if (!entry.is_object()) continue;
                    double mx = 0.0, my = 0.0, mz = 0.0;
                    bool found = false;
                    std::string label = entry.value("name", std::string{});
                    if (entry.contains("coord") && entry["coord"].is_array() && entry["coord"].size() >= 3) {
                        mx = axX.resolveCoord(entry["coord"][0], 0);
                        my = axY.resolveCoord(entry["coord"][1], 0);
                        mz = axZ.resolveCoord(entry["coord"][2], 0);
                        found = true;
                    } else if (entry.contains("type") && entry["type"].is_string()) {
                        const std::string kind = entry["type"].get<std::string>();
                        if (kind == "max" || kind == "min") {
                            double bestZ = (kind == "max") ? -1e300 : 1e300;
                            for (const auto& it : s->data().items()) {
                                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                                if ((kind == "max" && it.values[2] > bestZ) || (kind == "min" && it.values[2] < bestZ)) {
                                    bestZ = it.values[2]; mx = it.values[0]; my = it.values[1]; mz = it.values[2]; found = true;
                                }
                            }
                            if (label.empty()) label = (kind == "max" ? "Max" : "Min");
                        } else if (kind == "average") {
                            double sx = 0.0, sy = 0.0, sz = 0.0; int cnt = 0;
                            for (const auto& it : s->data().items()) {
                                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                                sx += it.values[0]; sy += it.values[1]; sz += it.values[2]; ++cnt;
                            }
                            if (cnt > 0) {
                                mx = sx / cnt; my = sy / cnt; mz = sz / cnt; found = true;
                                if (label.empty()) label = "Avg";
                            }
                        }
                    }
                    if (!found) continue;
                    zr::Color mCol = defCol;
                    if (entry.contains("itemStyle") && entry["itemStyle"].is_object() && entry["itemStyle"].contains("color")) {
                        mCol = util::parseColor(entry["itemStyle"].value("color", std::string{})).value_or(mCol);
                    }
                    const Vec3 anchor = mapPoint(mx, my, mz, onBand);
                    const Vec3 beacon = {anchor.x, anchor.y + 0.16f, anchor.z};
                    scene.addLine(anchor, beacon, mCol, 1.6f, 4);
                    scene.addSphere(beacon, 5.2f, mCol, 4, false, -1, -1, "", "", "", mz);
                    const std::string txt = label.empty()
                        ? util::formatNumber(mz, 1)
                        : (label + ": " + util::formatNumber(mz, 1));
                    const auto lp = cam.project({beacon.x, beacon.y + 0.09f, beacon.z});
                    scene.labels.push_back({txt, lp, ctx.ecModel.textColor(), 9.8f, zr::TextAlign::Center});
                }
            }
        }

        // 3D markLine (zAxis horizontal threshold plane frame or 2-point 3D coord segment)
        if (s->has("markLine", true)) {
            const auto mlM = s->getModel("markLine");
            const Option* mlData = mlM.getRaw("data", true);
            const zr::Color defCol = mlM.getModel("lineStyle").getColor("color", true)
                .value_or(util::parseColor("#ef4444").value_or(sCol));
            const float defW = mlM.getModel("lineStyle").getFloat("width", 1.6f, true);
            if (mlData && mlData->is_array()) {
                for (const auto& entry : *mlData) {
                    if (entry.is_object() && (entry.contains("zAxis") || entry.contains("yAxis"))) {
                        const double zVal = entry.contains("zAxis")
                            ? axZ.resolveCoord(entry["zAxis"], 0)
                            : axZ.resolveCoord(entry["yAxis"], 0);
                        const float yM = axZ.normalize(zVal, false) * boxH * ctx.animProgress;
                        const std::string lbl = entry.value("name", util::formatNumber(zVal, 1));
                        scene.addPoly({{-hx, yM, -hz}, {hx, yM, -hz}, {hx, yM, hz}, {-hx, yM, hz}},
                                      util::withAlpha(defCol, 0.08f), defCol, defW, 4);
                        const auto lp = cam.project({frontX + (frontX > 0 ? 0.12f : -0.12f), yM, frontZ});
                        scene.labels.push_back({lbl, lp, defCol, 9.8f,
                                                frontX > 0 ? zr::TextAlign::Left : zr::TextAlign::Right});
                    } else if (entry.is_array() && entry.size() >= 2 &&
                               entry[0].is_object() && entry[1].is_object() &&
                               entry[0].contains("coord") && entry[1].contains("coord") &&
                               entry[0]["coord"].is_array() && entry[0]["coord"].size() >= 3 &&
                               entry[1]["coord"].is_array() && entry[1]["coord"].size() >= 3) {
                        const Vec3 a = mapPoint(axX.resolveCoord(entry[0]["coord"][0], 0),
                                                axY.resolveCoord(entry[0]["coord"][1], 0),
                                                axZ.resolveCoord(entry[0]["coord"][2], 0), false);
                        const Vec3 b = mapPoint(axX.resolveCoord(entry[1]["coord"][0], 0),
                                                axY.resolveCoord(entry[1]["coord"][1], 0),
                                                axZ.resolveCoord(entry[1]["coord"][2], 0), false);
                        scene.addLine(a, b, defCol, defW, 4);
                        const std::string lbl = entry[0].value("name", std::string{});
                        if (!lbl.empty()) {
                            scene.labels.push_back({lbl, cam.project((a + b) * 0.5f + Vec3{0, 0.08f, 0}), defCol, 9.8f});
                        }
                    }
                }
            }
        }

        // 3D markArea (zAxis horizontal slab volume or 2-corner [coord0, coord1] 3D bounding box)
        if (s->has("markArea", true)) {
            const auto maM = s->getModel("markArea");
            const Option* maData = maM.getRaw("data", true);
            const zr::Color defFill = maM.getModel("itemStyle").getColor("color", true)
                .value_or(util::parseColor("#38bdf8").value_or(sCol));
            const float defOpacity = std::clamp(maM.getModel("itemStyle").getFloat("opacity", 0.14f, true), 0.04f, 0.65f);
            if (maData && maData->is_array()) {
                for (const auto& pair : *maData) {
                    if (!pair.is_array() || pair.size() < 2 || !pair[0].is_object() || !pair[1].is_object()) continue;
                    const auto& p0 = pair[0];
                    const auto& p1 = pair[1];
                    float x0 = -hx, x1 = hx, y0 = 0.0f, y1 = boxH, z0 = -hz, z1 = hz;
                    bool valid = false;
                    if ((p0.contains("zAxis") || p0.contains("yAxis")) && (p1.contains("zAxis") || p1.contains("yAxis"))) {
                        const double zv0 = p0.contains("zAxis") ? axZ.resolveCoord(p0["zAxis"], 0) : axZ.resolveCoord(p0["yAxis"], 0);
                        const double zv1 = p1.contains("zAxis") ? axZ.resolveCoord(p1["zAxis"], 0) : axZ.resolveCoord(p1["yAxis"], 0);
                        const float ya = axZ.normalize(zv0, false) * boxH * ctx.animProgress;
                        const float yb = axZ.normalize(zv1, false) * boxH * ctx.animProgress;
                        y0 = (std::min)(ya, yb);
                        y1 = (std::max)(ya, yb);
                        valid = true;
                    } else if (p0.contains("coord") && p1.contains("coord") &&
                               p0["coord"].is_array() && p0["coord"].size() >= 3 &&
                               p1["coord"].is_array() && p1["coord"].size() >= 3) {
                        const Vec3 a = mapPoint(axX.resolveCoord(p0["coord"][0], 0),
                                                axY.resolveCoord(p0["coord"][1], 0),
                                                axZ.resolveCoord(p0["coord"][2], 0), false);
                        const Vec3 b = mapPoint(axX.resolveCoord(p1["coord"][0], 0),
                                                axY.resolveCoord(p1["coord"][1], 0),
                                                axZ.resolveCoord(p1["coord"][2], 0), false);
                        x0 = (std::min)(a.x, b.x); x1 = (std::max)(a.x, b.x);
                        y0 = (std::min)(a.y, b.y); y1 = (std::max)(a.y, b.y);
                        z0 = (std::min)(a.z, b.z); z1 = (std::max)(a.z, b.z);
                        valid = true;
                    }
                    if (!valid) continue;
                    zr::Color boxCol = defFill;
                    if (p0.contains("itemStyle") && p0["itemStyle"].is_object() && p0["itemStyle"].contains("color")) {
                        boxCol = util::parseColor(p0["itemStyle"].value("color", std::string{})).value_or(boxCol);
                    }
                    const zr::Color fillC = util::withAlpha(boxCol, defOpacity);
                    const zr::Color edgeC = util::withAlpha(boxCol, (std::min)(0.9f, defOpacity * 3.5f));
                    scene.addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}, fillC, edgeC, 1.1f, 3);
                    const std::string lbl = p0.value("name", std::string{});
                    if (!lbl.empty()) {
                        scene.labels.push_back({lbl, cam.project({(x0 + x1) * 0.5f, y1 + 0.08f, (z0 + z1) * 0.5f}),
                                                edgeC, 10.0f, zr::TextAlign::Center});
                    }
                }
            }
        }
    }

    // Optional grid3D.axisPointer 3D crosshair projection lines on hovered datum
    const bool showAxisPtr = grid3d
        ? grid3d->getModel("axisPointer").getBool("show", true, true)
        : true;
    if (showAxisPtr && hoveredWorldPos.has_value()) {
        const Vec3 hp = *hoveredWorldPos;
        const zr::Color ptrCol = grid3d
            ? grid3d->getModel("axisPointer").getModel("lineStyle").getColor("color", true)
                .value_or(util::withAlpha(hoveredColor, 0.85f))
            : util::withAlpha(hoveredColor, 0.85f);
        const float ptrW = grid3d
            ? grid3d->getModel("axisPointer").getModel("lineStyle").getFloat("width", 1.3f, true)
            : 1.3f;
        // Vertical drop to floor + horizontal projections to both adaptive back walls
        scene.addLine(hp, {hp.x, 0.0f, hp.z}, ptrCol, ptrW, 4);
        scene.addLine(hp, {hp.x, hp.y, backZ}, ptrCol, ptrW, 4);
        scene.addLine(hp, {backX, hp.y, hp.z}, ptrCol, ptrW, 4);
        // Floor traces to walls
        scene.addLine({hp.x, 0.004f, hp.z}, {hp.x, 0.004f, backZ}, util::withAlpha(ptrCol, 0.6f), ptrW * 0.85f, 4);
        scene.addLine({hp.x, 0.004f, hp.z}, {backX, 0.004f, hp.z}, util::withAlpha(ptrCol, 0.6f), ptrW * 0.85f, 4);
        // Floor target dot
        scene.addSphere({hp.x, 0.006f, hp.z}, 3.2f, ptrCol, 4, false, -1, -1, "", "", "", 0.0);
    }

    scene.emitToStorage(ctx, "ec-grid-3d", 2);
}

void renderGraph3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.0f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    Scene3DBuilder scene(cam);

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        if (s->subType() != "graph3D" && s->subType() != "graphGL") continue;
        const Option* nodesOpt = s->getRaw("data", true);
        if (!nodesOpt) nodesOpt = s->getRaw("nodes", true);
        const Option* linksOpt = s->getRaw("links", true);
        if (!linksOpt) linksOpt = s->getRaw("edges", true);
        if (!nodesOpt || !nodesOpt->is_array()) continue;

        GraphData graph = GraphData::fromOption(*nodesOpt, linksOpt ? *linksOpt : Option::array());
        const std::size_t n = graph.nodes.size();
        if (n == 0) continue;

        std::vector<zr::Color> catColors;
        if (const auto* cats = s->getRaw("categories", true); cats && cats->is_array()) {
            for (std::size_t ci = 0; ci < cats->size(); ++ci) {
                zr::Color c = ctx.ecModel.getPaletteColor(ci);
                if ((*cats)[ci].is_object() && (*cats)[ci].contains("itemStyle") &&
                    (*cats)[ci]["itemStyle"].is_object() && (*cats)[ci]["itemStyle"].contains("color")) {
                    c = util::parseColor((*cats)[ci]["itemStyle"].value("color", std::string{})).value_or(c);
                }
                catColors.push_back(c);
            }
        }

        // Seed deterministic 3D Fibonacci sphere positions
        std::vector<Vec3> pos(n);
        constexpr float kGoldenAngle = 2.39996322972865332f;
        for (std::size_t i = 0; i < n; ++i) {
            const float y = 1.0f - (2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n));
            const float rad = std::sqrt((std::max)(0.0f, 1.0f - y * y));
            const float theta = kGoldenAngle * static_cast<float>(i);
            pos[i] = {std::cos(theta) * rad * 0.85f, y * 0.85f, std::sin(theta) * rad * 0.85f};
        }

        // 3D Fruchterman-Reingold force-directed layout when layout != "spherical"
        const std::string layoutMode = s->getString("layout", "force", true);
        if (layoutMode != "spherical" && n > 1) {
            const float kOpt = std::cbrt(8.0f / static_cast<float>(n)) * 0.65f;
            float temp = 0.22f;
            std::vector<Vec3> disp(n);
            for (int iter = 0; iter < 42; ++iter) {
                std::fill(disp.begin(), disp.end(), Vec3{0, 0, 0});
                for (std::size_t i = 0; i < n; ++i) {
                    for (std::size_t j = i + 1; j < n; ++j) {
                        Vec3 d = pos[i] - pos[j];
                        const float dist = (std::max)(0.04f, std::sqrt(dot3(d, d)));
                        const float rep = (kOpt * kOpt) / dist;
                        const Vec3 f = d * (rep / dist);
                        disp[i] = disp[i] + f;
                        disp[j] = disp[j] - f;
                    }
                }
                for (const auto& e : graph.edges) {
                    const std::size_t u = static_cast<std::size_t>(e.source);
                    const std::size_t v = static_cast<std::size_t>(e.target);
                    if (u >= n || v >= n || u == v) continue;
                    Vec3 d = pos[u] - pos[v];
                    const float dist = (std::max)(0.04f, std::sqrt(dot3(d, d)));
                    const float att = (dist * dist) / (std::max)(0.05f, kOpt);
                    const Vec3 f = d * (att / dist);
                    disp[u] = disp[u] - f;
                    disp[v] = disp[v] + f;
                }
                for (std::size_t i = 0; i < n; ++i) {
                    // Mild centering gravity
                    disp[i] = disp[i] - pos[i] * 0.35f;
                    const float len = std::sqrt(dot3(disp[i], disp[i]));
                    if (len > 1e-5f) {
                        const float step = (std::min)(len, temp);
                        pos[i] = pos[i] + disp[i] * (step / len);
                    }
                    pos[i].x = std::clamp(pos[i].x, -1.05f, 1.05f);
                    pos[i].y = std::clamp(pos[i].y, -0.95f, 0.95f);
                    pos[i].z = std::clamp(pos[i].z, -1.05f, 1.05f);
                }
                temp *= 0.94f;
            }
        }

        const auto ls = s->getModel("lineStyle");
        const zr::Color edgeCol = ls.getColor("color", true)
            .value_or(util::withAlpha(ctx.ecModel.axisLineColor(), 0.48f));
        const float edgeW = ls.getFloat("width", 1.3f, true);
        const bool showLbl = s->getModel("label").getBool("show", true, true);

        for (const auto& e : graph.edges) {
            const std::size_t u = static_cast<std::size_t>(e.source);
            const std::size_t v = static_cast<std::size_t>(e.target);
            if (u < n && v < n) {
                scene.addLine(pos[u] * ctx.animProgress, pos[v] * ctx.animProgress, edgeCol, edgeW, 2);
            }
        }

        for (std::size_t i = 0; i < n; ++i) {
            const auto& nd = graph.nodes[i];
            const Vec3 p = pos[i] * ctx.animProgress;
            const zr::Color col = (nd.category >= 0 && static_cast<std::size_t>(nd.category) < catColors.size())
                ? catColors[static_cast<std::size_t>(nd.category)]
                : ctx.ecModel.getPaletteColor(static_cast<std::size_t>(nd.category >= 0 ? nd.category : i));
            const float rPx = (std::max)(4.5f, nd.symbolSize * 0.42f);
            scene.addSphere(p, rPx, col, 3, true, s->seriesIndex(), static_cast<int>(i),
                            nd.id, nd.name, s->name(), nd.value);
            if (showLbl && !nd.name.empty()) {
                const auto lp = cam.project(p);
                scene.labels.push_back({nd.name, {lp.x, lp.y + rPx + 8.0f}, ctx.ecModel.textColor(), 10.0f});
            }
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-graph-3d", 2);
    }
}

void renderFlowGLScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const bool hasGrid3D = ctx.ecModel.getComponent("grid3D", 0) != nullptr;
    const float alpha = hasGrid3D ? v3.alpha : (v3.initialized ? v3.alpha : 42.0f);
    const float beta = hasGrid3D ? v3.beta : (v3.initialized ? v3.beta : 18.0f);
    const Camera3D cam(ctx.width, ctx.height, alpha, beta, v3.distance, 0.10f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    Scene3DBuilder scene(cam);

    const bool hasVisualMap = !ctx.ecModel.getComponents("visualMap").empty();
    std::optional<visual::VisualMapping> vm;
    if (hasVisualMap) {
        if (auto vmComp = ctx.ecModel.getComponent("visualMap", 0)) {
            visual::VisualMapping m;
            m.initFromModel(*vmComp, ctx.ecModel);
            vm = std::move(m);
        }
    }

    const float boxW = 2.1f;
    const float boxD = 1.6f;
    const float hx = boxW * 0.5f;
    const float hz = boxD * 0.5f;

    // Subtle recessed flow stage plane when standalone
    if (!hasGrid3D) {
        const zr::Color axisCol = ctx.ecModel.axisLineColor();
        scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                      util::withAlpha(axisCol, 0.05f), util::withAlpha(axisCol, 0.28f), 1.0f, 0);
        for (int k = 1; k < 4; ++k) {
            const float tx = -hx + boxW * static_cast<float>(k) / 4.0f;
            const float tz = -hz + boxD * static_cast<float>(k) / 4.0f;
            scene.addLine({tx, 0, -hz}, {tx, 0, hz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
            scene.addLine({-hx, 0, tz}, {hx, 0, tz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
        }
    }

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "flowGL") continue;

        struct FlowSample { double x, y, vx, vy; };
        std::vector<FlowSample> samples;
        double xMin = -3.0, xMax = 3.0, yMin = -2.2, yMax = 2.2;

        if (!s->data().empty()) {
            double loX = 1e300, hiX = -1e300, loY = 1e300, hiY = -1e300;
            for (const auto& it : s->data().items()) {
                if (it.filteredOut || it.values.size() < 4) continue;
                const double x = it.values[0], y = it.values[1], vx = it.values[2], vy = it.values[3];
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(vx) || !std::isfinite(vy)) continue;
                samples.push_back({x, y, vx, vy});
                loX = (std::min)(loX, x); hiX = (std::max)(hiX, x);
                loY = (std::min)(loY, y); hiY = (std::max)(hiY, y);
            }
            if (!samples.empty()) {
                xMin = loX; xMax = (hiX > loX) ? hiX : loX + 1.0;
                yMin = loY; yMax = (hiY > loY) ? hiY : loY + 1.0;
            }
        }

        std::string preset = "vortex";
        std::string vxExpr, vyExpr;
        if (const Option* eq = s->getRaw("equation", true); eq && eq->is_object()) {
            preset = eq->value("preset", eq->value("type", preset));
            if (eq->contains("vx") && (*eq)["vx"].is_string()) vxExpr = (*eq)["vx"].get<std::string>();
            if (eq->contains("vy") && (*eq)["vy"].is_string()) vyExpr = (*eq)["vy"].get<std::string>();
            if (eq->contains("x") && (*eq)["x"].is_object()) {
                xMin = (*eq)["x"].value("min", xMin);
                xMax = (*eq)["x"].value("max", xMax);
            }
            if (eq->contains("y") && (*eq)["y"].is_object()) {
                yMin = (*eq)["y"].value("min", yMin);
                yMax = (*eq)["y"].value("max", yMax);
            }
        }
        if (xMax <= xMin) xMax = xMin + 1.0;
        if (yMax <= yMin) yMax = yMin + 1.0;

        auto evalField = [&](double x, double y) -> std::pair<double, double> {
            if (!samples.empty()) {
                double wSum = 0.0, vxSum = 0.0, vySum = 0.0;
                for (const auto& sp : samples) {
                    const double dx = x - sp.x;
                    const double dy = y - sp.y;
                    const double d2 = dx * dx + dy * dy;
                    if (d2 < 1e-8) return {sp.vx, sp.vy};
                    const double w = 1.0 / (d2 + 0.05);
                    wSum += w;
                    vxSum += w * sp.vx;
                    vySum += w * sp.vy;
                }
                return wSum > 0.0 ? std::pair<double, double>{vxSum / wSum, vySum / wSum} : std::pair<double, double>{0.0, 0.0};
            }
            if (!vxExpr.empty() && !vyExpr.empty()) {
                return {ExprEval3D(vxExpr, x, y).eval(), ExprEval3D(vyExpr, x, y).eval()};
            }
            if (preset == "dipole") {
                const double x1 = x + 1.15, x2 = x - 1.15;
                const double r1 = x1 * x1 + y * y + 0.25;
                const double r2 = x2 * x2 + y * y + 0.25;
                return {-y / r1 + y / r2, x1 / r1 - x2 / r2};
            }
            if (preset == "saddle") {
                return {x * 0.65, -y * 0.65};
            }
            if (preset == "wave") {
                return {1.0, std::cos(x * 1.4) * 0.85};
            }
            // Default "vortex" swirl
            const double r2 = x * x + y * y + 0.35;
            return {-y / std::sqrt(r2) - 0.12 * x, x / std::sqrt(r2) - 0.12 * y};
        };

        const int nx = std::clamp(s->getInt("gridX", 9, true), 4, 16);
        const int ny = std::clamp(s->getInt("gridY", 7, true), 4, 14);
        const int steps = std::clamp(s->getInt("steps", 12, true), 4, 24);
        const float elevScale = s->getFloat("elevation", 0.28f, true);
        const float lineW = s->getModel("lineStyle").getFloat("width", 1.8f, true);
        const bool animate = s->getBool("animate", true, true);
        const double spanX = xMax - xMin;
        const double spanY = yMax - yMin;
        const double dt = (std::min)(spanX, spanY) * 0.032;

        // First pass: trace RK2 streamlines and discover max speed for color normalization
        struct TracePt { double x, y, speed; };
        std::vector<std::vector<TracePt>> traces;
        traces.reserve(static_cast<std::size_t>(nx * ny));
        double maxSpeed = 1e-4;

        for (int iy = 0; iy < ny; ++iy) {
            const double ty = (static_cast<double>(iy) + 0.5) / static_cast<double>(ny);
            for (int ix = 0; ix < nx; ++ix) {
                const double tx = (static_cast<double>(ix) + 0.5) / static_cast<double>(nx);
                double cx = xMin + tx * spanX;
                double cy = yMin + ty * spanY;
                std::vector<TracePt> tr;
                tr.reserve(static_cast<std::size_t>(steps + 1));
                for (int k = 0; k <= steps; ++k) {
                    const auto [vx0, vy0] = evalField(cx, cy);
                    const double spd = std::hypot(vx0, vy0);
                    maxSpeed = (std::max)(maxSpeed, spd);
                    tr.push_back({cx, cy, spd});
                    if (spd < 1e-5) break;
                    // Normalized RK2 midpoint step so slow regions still draw readable streamlines
                    const double ux0 = vx0 / spd;
                    const double uy0 = vy0 / spd;
                    const double mx = cx + ux0 * dt * 0.5;
                    const double my = cy + uy0 * dt * 0.5;
                    const auto [vx1, vy1] = evalField(mx, my);
                    const double spd1 = std::hypot(vx1, vy1);
                    if (spd1 < 1e-5) break;
                    cx += (vx1 / spd1) * dt;
                    cy += (vy1 / spd1) * dt;
                    if (cx < xMin || cx > xMax || cy < yMin || cy > yMax) break;
                }
                if (tr.size() >= 2) traces.push_back(std::move(tr));
            }
        }

        auto toWorld = [&](double x, double y, double spd) -> Vec3 {
            const float u = static_cast<float>((x - xMin) / spanX);
            const float v = static_cast<float>((y - yMin) / spanY);
            const float h = static_cast<float>(std::clamp(spd / maxSpeed, 0.0, 1.0)) * elevScale * ctx.animProgress;
            return {-hx + u * boxW, h + 0.02f, -hz + v * boxD};
        };

        for (std::size_t ti = 0; ti < traces.size(); ++ti) {
            const auto& tr = traces[ti];
            const std::size_t segs = tr.size() - 1;
            const std::string tid = "flow_" + std::to_string(ti);
            const std::string tname = "(" + util::formatNumber(tr[0].x, 1) + ", " + util::formatNumber(tr[0].y, 1) + ")";
            const double meanSpd = tr[tr.size() / 2].speed;

            for (std::size_t k = 0; k < segs; ++k) {
                const float frac = static_cast<float>(k + 1) / static_cast<float>(segs);
                const double avgSpd = (tr[k].speed + tr[k + 1].speed) * 0.5;
                const float normSpd = static_cast<float>(std::clamp(avgSpd / maxSpeed, 0.0, 1.0));
                const zr::Color baseCol = vm ? vm->mapColor(avgSpd) : defaultHeightColor(normSpd);
                const float alphaSeg = 0.25f + 0.72f * frac;
                const Vec3 w0 = toWorld(tr[k].x, tr[k].y, tr[k].speed);
                const Vec3 w1 = toWorld(tr[k + 1].x, tr[k + 1].y, tr[k + 1].speed);
                scene.addLine(w0, w1, util::withAlpha(baseCol, alphaSeg), lineW * (0.7f + 0.5f * frac), 3,
                              true, s->seriesIndex(), static_cast<int>(ti), tid, tname, s->name(), meanSpd, baseCol);
            }

            // Animated or static flow particle head along streamline
            const float phase = animate
                ? std::fmod(v3.effectPhase + static_cast<float>(ti) * 0.137f, 1.0f)
                : 0.85f;
            const float fIdx = phase * static_cast<float>(segs);
            const std::size_t idx0 = (std::min)(segs - 1, static_cast<std::size_t>(std::floor(fIdx)));
            const float sub = fIdx - static_cast<float>(idx0);
            const double px = tr[idx0].x + (tr[idx0 + 1].x - tr[idx0].x) * sub;
            const double py = tr[idx0].y + (tr[idx0 + 1].y - tr[idx0].y) * sub;
            const double ps = tr[idx0].speed + (tr[idx0 + 1].speed - tr[idx0].speed) * sub;
            const float normSpd = static_cast<float>(std::clamp(ps / maxSpeed, 0.0, 1.0));
            const zr::Color pCol = vm ? vm->mapColor(ps) : util::liftColor(defaultHeightColor(normSpd), 0.22f);
            scene.addSphere(toWorld(px, py, ps), 3.2f, pCol, 4, true,
                            s->seriesIndex(), static_cast<int>(ti), tid, tname, s->name(), ps);
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-flow-gl", 2);
    }
}

void renderPolygons3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const auto host3d = ctx.ecModel.getComponent("geo3D", 0)
        ? ctx.ecModel.getComponent("geo3D", 0)
        : ctx.ecModel.getComponent("grid3D", 0);
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.24f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(host3d.get());
    Scene3DBuilder scene(cam, light);

    struct PolyBuilding {
        int seriesIdx = 0;
        int dataIdx = 0;
        std::string seriesName;
        std::string id;
        std::string name;
        double height = 10.0;
        double value = 10.0;
        std::string shading = "lambert";
        bool showLabel = false;
        zr::Color labelColor{};
        float labelFontSize = 9.5f;
        std::optional<zr::Color> explicitColor;
        std::vector<std::vector<zr::Vec2>> rings;
    };

    std::vector<PolyBuilding> buildings;
    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300, maxH = 1.0;

    auto extractRing = [&](const Option& arr, std::vector<zr::Vec2>& ring) {
        if (!arr.is_array()) return;
        for (const auto& pt : arr) {
            if (pt.is_array() && pt.size() >= 2 && pt[0].is_number() && pt[1].is_number()) {
                const double x = pt[0].get<double>();
                const double y = pt[1].get<double>();
                ring.push_back({static_cast<float>(x), static_cast<float>(y)});
                minX = (std::min)(minX, x); maxX = (std::max)(maxX, x);
                minY = (std::min)(minY, y); maxY = (std::max)(maxY, y);
            }
        }
    };

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "polygons3D") continue;
        const Option* rawData = s->getRaw("data", true);
        if (!rawData || !rawData->is_array()) continue;
        const std::string shading = s->getString("shading", "lambert", true);
        const bool multiPoly = s->getBool("multiPolygon", false, true);
        const auto lblM = s->getModel("label");
        const bool showLbl = lblM.getBool("show", false, true);
        const zr::Color lblCol = lblM.getColor("color", true).value_or(ctx.ecModel.textColor());
        const float lblSz = lblM.getFloat("fontSize", 9.5f, true);
        const auto seriesItemColor = s->getModel("itemStyle").getColor("color", true);

        for (std::size_t i = 0; i < rawData->size(); ++i) {
            const auto& item = (*rawData)[i];
            PolyBuilding b;
            b.seriesIdx = s->seriesIndex();
            b.dataIdx = static_cast<int>(i);
            b.seriesName = s->name();
            b.shading = shading;
            b.showLabel = showLbl;
            b.labelColor = lblCol;
            b.labelFontSize = lblSz;
            b.explicitColor = seriesItemColor;

            const Option* coordsOpt = nullptr;
            if (item.is_object()) {
                b.name = item.value("name", "Block " + std::to_string(i + 1));
                b.id = item.value("id", b.name);
                b.height = item.value("height", item.value("value", 20.0));
                b.value = item.value("value", b.height);
                if (item.contains("itemStyle") && item["itemStyle"].is_object() && item["itemStyle"].contains("color")) {
                    if (auto c = util::parseColor(item["itemStyle"].value("color", std::string{}))) {
                        b.explicitColor = *c;
                    }
                }
                if (item.contains("coords") && item["coords"].is_array()) coordsOpt = &item["coords"];
            } else if (item.is_array()) {
                b.name = "Block " + std::to_string(i + 1);
                b.id = b.name;
                coordsOpt = &item;
            }
            if (!coordsOpt || coordsOpt->empty()) continue;

            const bool nestedRings = multiPoly ||
                ((*coordsOpt)[0].is_array() && !(*coordsOpt)[0].empty() && (*coordsOpt)[0][0].is_array());
            if (nestedRings) {
                for (const auto& rOpt : *coordsOpt) {
                    std::vector<zr::Vec2> ring;
                    extractRing(rOpt, ring);
                    if (ring.size() >= 3) b.rings.push_back(std::move(ring));
                }
            } else {
                std::vector<zr::Vec2> ring;
                extractRing(*coordsOpt, ring);
                if (ring.size() >= 3) b.rings.push_back(std::move(ring));
            }
            if (!b.rings.empty()) {
                maxH = (std::max)(maxH, std::abs(b.height));
                buildings.push_back(std::move(b));
            }
        }
    }
    if (buildings.empty()) return;

    const double spanX = (std::max)(1e-4, maxX - minX);
    const double spanY = (std::max)(1e-4, maxY - minY);
    const float stageW = 2.20f;
    const float stageD = 1.65f;
    const float scale = (std::min)(stageW * 0.86f / static_cast<float>(spanX),
                                   stageD * 0.86f / static_cast<float>(spanY));
    const double midX = (minX + maxX) * 0.5;
    const double midY = (minY + maxY) * 0.5;

    auto toWorld = [&](float px, float py, float h) -> Vec3 {
        return {
            static_cast<float>(px - midX) * scale,
            h,
            static_cast<float>(py - midY) * scale
        };
    };

    // Architectural ground slab & city block grid
    const float hx = stageW * 0.5f;
    const float hz = stageD * 0.5f;
    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                  util::withAlpha(axisCol, 0.06f), util::withAlpha(axisCol, 0.30f), 1.0f, 0);
    for (int k = 1; k < 5; ++k) {
        const float tx = -hx + stageW * static_cast<float>(k) / 5.0f;
        const float tz = -hz + stageD * static_cast<float>(k) / 5.0f;
        scene.addLine({tx, 0, -hz}, {tx, 0, hz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
        scene.addLine({-hx, 0, tz}, {hx, 0, tz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
    }

    std::optional<visual::VisualMapping> vm;
    if (!ctx.ecModel.getComponents("visualMap").empty()) {
        if (auto vmComp = ctx.ecModel.getComponent("visualMap", 0)) {
            visual::VisualMapping m;
            m.initFromModel(*vmComp, ctx.ecModel);
            vm = std::move(m);
        }
    }

    for (const auto& b : buildings) {
        const float normH = static_cast<float>(std::clamp(std::abs(b.height) / maxH, 0.05, 1.0));
        const float h = (0.08f + normH * 0.92f) * ctx.animProgress;
        const zr::Color baseCol = b.explicitColor
            ? *b.explicitColor
            : (vm ? vm->mapColor(b.height) : defaultHeightColor(normH));
        const zr::Color border = util::liftColor(baseCol, -0.25f);
        const bool hi = ctx.hovered && ctx.hovered->id == b.id;

        Vec3 labelSum{0, 0, 0};
        int labelPts = 0;

        for (const auto& ring : b.rings) {
            std::vector<Vec3> topPts;
            topPts.reserve(ring.size());
            for (const auto& pt : ring) {
                const Vec3 wp = toWorld(pt.x, pt.y, h);
                topPts.push_back(wp);
                labelSum = labelSum + wp;
                ++labelPts;
            }
            if (light.shadow && h > 0.02f) {
                const float shX = -light.dir.x / (std::max)(0.35f, light.dir.y) * h * 0.42f;
                const float shZ = -light.dir.z / (std::max)(0.35f, light.dir.y) * h * 0.42f;
                std::vector<Vec3> shPts;
                shPts.reserve(topPts.size());
                for (const auto& tp : topPts) {
                    shPts.push_back({tp.x + shX, 0.002f, tp.z + shZ});
                }
                scene.addPoly(shPts, zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }
            // Side walls around closed ring
            const std::size_t rn = topPts.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& a = topPts[k];
                const Vec3& c = topPts[(k + 1) % rn];
                const Vec3 e = c - a;
                const Vec3 n = normalize3({e.z, 0.0f, -e.x});
                scene.addPoly({{a.x, 0.0f, a.z}, {c.x, 0.0f, c.z}, c, a},
                              shadeBlinnPhong(baseCol, n, scene.viewDir, b.shading, hi, light),
                              border, 0.55f, 2, true, b.seriesIdx, b.dataIdx,
                              b.id, b.name, b.seriesName, b.value, baseCol);
            }
            // Rooftop cap
            scene.addPoly(topPts,
                          shadeBlinnPhong(baseCol, {0, 1, 0}, scene.viewDir, b.shading, hi, light),
                          border, 0.65f, 2, true, b.seriesIdx, b.dataIdx,
                          b.id, b.name, b.seriesName, b.value, baseCol);
        }

        if (b.showLabel && labelPts > 0 && !b.name.empty()) {
            const Vec3 center = labelSum * (1.0f / static_cast<float>(labelPts));
            const auto lp = cam.project({center.x, h + 0.06f, center.z});
            scene.labels.push_back({b.name, lp, b.labelColor, b.labelFontSize});
        }
    }

    scene.emitToStorage(ctx, "ec-polygons-3d", 2);
}

void renderPie3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const float alpha = v3.initialized ? v3.alpha : 32.0f;
    const float beta = v3.initialized ? v3.beta : 18.0f;
    const Camera3D cam(ctx.width, ctx.height, alpha, beta, v3.distance, 0.14f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const auto host3d = ctx.ecModel.getComponent("grid3D", 0);
    const Light3D light = parseLight3D(host3d.get());
    Scene3DBuilder scene(cam, light);

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "pie3D") continue;

        double total = 0.0;
        double maxVal = 1.0;
        for (const auto& it : s->data().items()) {
            if (it.filteredOut) continue;
            if (!ctx.ecModel.isLegendSelected(it.name)) continue;
            const double v = (std::max)(0.0, it.primaryValue());
            total += v;
            maxVal = (std::max)(maxVal, v);
        }
        if (total <= 1e-9) continue;

        auto parseRad = [](const Option& o, float fallback) -> float {
            if (o.is_number()) return std::clamp(o.get<float>() / 100.0f, 0.0f, 1.25f);
            if (o.is_string()) {
                const auto& str = o.get_ref<const std::string&>();
                const double n = std::strtod(str.c_str(), nullptr);
                if (str.find('%') != std::string::npos) return std::clamp(static_cast<float>(n) / 100.0f, 0.0f, 1.25f);
                return std::clamp(static_cast<float>(n) / 100.0f, 0.0f, 1.25f);
            }
            return fallback;
        };
        float rIn = 0.0f, rOut = 1.02f;
        if (const Option* rad = s->getRaw("radius", true)) {
            if (rad->is_array() && rad->size() >= 2) {
                rIn = parseRad((*rad)[0], 0.0f) * 1.32f;
                rOut = parseRad((*rad)[1], 0.78f) * 1.32f;
            } else {
                rOut = parseRad(*rad, 0.78f) * 1.32f;
            }
        }
        if (rOut <= rIn + 0.05f) rOut = rIn + 0.55f;

        const float baseDepth = std::clamp(s->getFloat("depth", s->getFloat("height", 0.34f, true), true), 0.08f, 1.1f);
        const bool isRose = s->has("roseType", true) &&
            !(s->getRaw("roseType", true)->is_boolean() && !s->getRaw("roseType", true)->get<bool>());
        const float padRad = std::clamp(s->getFloat("padAngle", 1.5f, true), 0.0f, 12.0f) * kDegToRad;
        const float selOffset = std::clamp(s->getFloat("selectedOffset", 12.0f, true) * 0.012f, 0.04f, 0.35f);
        const std::string shading = s->getString("shading", "realistic", true);
        const auto lblM = s->getModel("label");
        const bool showLbl = lblM.getBool("show", true, true);
        const zr::Color lblCol = lblM.getColor("color", true).value_or(ctx.ecModel.textColor());
        const float lblSz = lblM.getFloat("fontSize", 10.0f, true);
        const bool showShadow = light.shadow || s->getBool("shadow", true, true);

        float curAng = s->getFloat("startAngle", 90.0f, true) * kDegToRad;
        for (std::size_t i = 0; i < s->data().count(); ++i) {
            const auto& it = s->data().item(i);
            if (it.filteredOut || !ctx.ecModel.isLegendSelected(it.name)) continue;
            const double val = (std::max)(0.0, it.primaryValue());
            if (val <= 1e-9) continue;

            const float sweep = static_cast<float>((val / total) * (2.0 * kPi)) * ctx.animProgress;
            const float a0 = curAng + padRad * 0.5f;
            const float a1 = curAng + sweep - padRad * 0.5f;
            curAng += sweep;
            if (a1 <= a0 + 0.01f) continue;

            const float midA = (a0 + a1) * 0.5f;
            const bool selected = ctx.ecModel.isPieSliceSelected(s->seriesIndex(), it.id);
            const bool hi = ctx.hovered && ctx.hovered->id == it.id;
            const float expR = selected ? selOffset : (hi ? selOffset * 0.45f : 0.0f);
            const float ox = std::cos(midA) * expR;
            const float oz = std::sin(midA) * expR;

            float sliceH = baseDepth;
            if (it.rawItem.is_object() && it.rawItem.contains("height") && it.rawItem["height"].is_number()) {
                sliceH = std::clamp(it.rawItem["height"].get<float>(), 0.08f, 1.2f);
            } else if (isRose) {
                sliceH = baseDepth * (0.45f + 0.95f * static_cast<float>(val / maxVal));
            }
            sliceH *= ctx.animProgress;

            const zr::Color col = it.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
            const zr::Color border = util::liftColor(col, -0.22f);

            const int segs = std::clamp(static_cast<int>(std::ceil((a1 - a0) / (kPi / 14.0f))), 3, 28);
            std::vector<Vec3> topRing;
            topRing.reserve(static_cast<std::size_t>(segs * 2 + 2));

            for (int k = 0; k <= segs; ++k) {
                const float ang = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                topRing.push_back({ox + std::cos(ang) * rOut, sliceH, oz + std::sin(ang) * rOut});
            }
            if (rIn > 0.02f) {
                for (int k = segs; k >= 0; --k) {
                    const float ang = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                    topRing.push_back({ox + std::cos(ang) * rIn, sliceH, oz + std::sin(ang) * rIn});
                }
            } else {
                topRing.push_back({ox, sliceH, oz});
            }

            if (showShadow) {
                std::vector<Vec3> shPoly;
                shPoly.reserve(topRing.size());
                for (const auto& tp : topRing) shPoly.push_back({tp.x + 0.06f, 0.002f, tp.z + 0.06f});
                scene.addPoly(shPoly, zr::Color(0.0f, 0.0f, 0.0f, 0.12f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }

            // Outer curved cylinder wall
            for (int k = 0; k < segs; ++k) {
                const float ang0 = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                const float ang1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / static_cast<float>(segs);
                const float mAng = (ang0 + ang1) * 0.5f;
                const Vec3 n{std::cos(mAng), 0.0f, std::sin(mAng)};
                const Vec3 p0{ox + std::cos(ang0) * rOut, 0.0f, oz + std::sin(ang0) * rOut};
                const Vec3 p1{ox + std::cos(ang1) * rOut, 0.0f, oz + std::sin(ang1) * rOut};
                scene.addPoly({p0, p1, {p1.x, sliceH, p1.z}, {p0.x, sliceH, p0.z}},
                              shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                              zr::Color(0, 0, 0, 0), 0.0f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
            }
            // Inner curved donut wall
            if (rIn > 0.02f) {
                for (int k = 0; k < segs; ++k) {
                    const float ang0 = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                    const float ang1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / static_cast<float>(segs);
                    const float mAng = (ang0 + ang1) * 0.5f;
                    const Vec3 n{-std::cos(mAng), 0.0f, -std::sin(mAng)};
                    const Vec3 p0{ox + std::cos(ang0) * rIn, 0.0f, oz + std::sin(ang0) * rIn};
                    const Vec3 p1{ox + std::cos(ang1) * rIn, 0.0f, oz + std::sin(ang1) * rIn};
                    scene.addPoly({p1, p0, {p0.x, sliceH, p0.z}, {p1.x, sliceH, p1.z}},
                                  shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                                  zr::Color(0, 0, 0, 0), 0.0f, 2, true,
                                  s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
                }
            }
            // Start & end radial cut walls
            {
                const Vec3 i0{ox + std::cos(a0) * rIn, 0.0f, oz + std::sin(a0) * rIn};
                const Vec3 o0{ox + std::cos(a0) * rOut, 0.0f, oz + std::sin(a0) * rOut};
                const Vec3 n0{std::sin(a0), 0.0f, -std::cos(a0)};
                scene.addPoly({i0, o0, {o0.x, sliceH, o0.z}, {i0.x, sliceH, i0.z}},
                              shadeBlinnPhong(col, n0, scene.viewDir, shading, hi, light),
                              border, 0.45f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);

                const Vec3 i1{ox + std::cos(a1) * rIn, 0.0f, oz + std::sin(a1) * rIn};
                const Vec3 o1{ox + std::cos(a1) * rOut, 0.0f, oz + std::sin(a1) * rOut};
                const Vec3 n1{-std::sin(a1), 0.0f, std::cos(a1)};
                scene.addPoly({o1, i1, {i1.x, sliceH, i1.z}, {o1.x, sliceH, o1.z}},
                              shadeBlinnPhong(col, n1, scene.viewDir, shading, hi, light),
                              border, 0.45f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
            }
            // Shaded top cap
            scene.addPoly(topRing,
                          shadeBlinnPhong(col, {0, 1, 0}, scene.viewDir, shading, hi, light),
                          border, 0.55f, 2, true,
                          s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);

            if (showLbl && !it.name.empty()) {
                const Vec3 edgeP{ox + std::cos(midA) * (rOut * 0.96f), sliceH, oz + std::sin(midA) * (rOut * 0.96f)};
                const Vec3 tipP{ox + std::cos(midA) * (rOut * 1.24f), sliceH + 0.14f, oz + std::sin(midA) * (rOut * 1.24f)};
                scene.addLine(edgeP, tipP, util::withAlpha(col, 0.85f), 1.1f, 4);
                const auto lp = cam.project(tipP);
                const float pct = static_cast<float>((val / total) * 100.0);
                const std::string ltxt = it.name + " " + util::formatNumber(pct, 0) + "%";
                scene.labels.push_back({ltxt, {lp.x + (lp.x >= ctx.width * 0.5f ? 6.0f : -6.0f), lp.y},
                                        lblCol, lblSz,
                                        lp.x >= ctx.width * 0.5f ? zr::TextAlign::Left : zr::TextAlign::Right});
            }
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-pie-3d", 2);
    }
}

} // namespace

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
