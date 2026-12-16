#include "gChart/util/geo_json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace gChart::util {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

#include "builtin_maps.inc"

std::mutex& mapRegistryMutex() {
    static std::mutex m;
    return m;
}

std::unordered_map<std::string, GeoMapData>& mapRegistry() {
    static std::unordered_map<std::string, GeoMapData> reg;
    return reg;
}

GeoMapData buildBuiltinMap(const std::string& name,
                           const float* coords,
                           const unsigned int (*rings)[2],
                           const BuiltinRegionDesc* regions,
                           std::size_t regionCount) {
    GeoMapData out;
    out.name = name;
    out.regions.reserve(regionCount);
    for (std::size_t i = 0; i < regionCount; ++i) {
        GeoRegion gr;
        gr.name = regions[i].name;
        gr.centroid = {regions[i].cx, regions[i].cy};
        gr.polygons.reserve(regions[i].ringCount);
        for (unsigned int r = 0; r < regions[i].ringCount; ++r) {
            const unsigned int off = rings[regions[i].ringOffset + r][0];
            const unsigned int cnt = rings[regions[i].ringOffset + r][1];
            std::vector<zr::Vec2> poly;
            poly.reserve(cnt);
            for (unsigned int k = 0; k < cnt; ++k) {
                poly.emplace_back(coords[(off + k) * 2], coords[(off + k) * 2 + 1]);
            }
            if (poly.size() >= 3) gr.polygons.push_back(std::move(poly));
        }
        if (!gr.polygons.empty()) out.regions.push_back(std::move(gr));
    }
    return out;
}

void ensureBuiltinsRegisteredLocked() {
    static bool seeded = false;
    if (seeded) return;
    seeded = true;
    auto& reg = mapRegistry();
    if (reg.find("world") == reg.end()) {
        reg["world"] = buildBuiltinMap("world", kWorldMap_coords, kWorldMap_rings,
                                       kWorldMap_regions,
                                       sizeof(kWorldMap_regions) / sizeof(kWorldMap_regions[0]));
    }
    if (reg.find("china") == reg.end()) {
        reg["china"] = buildBuiltinMap("china", kChinaMap_coords, kChinaMap_rings,
                                       kChinaMap_regions,
                                       sizeof(kChinaMap_regions) / sizeof(kChinaMap_regions[0]));
    }
}

// Decode UTF-8 string into Unicode codepoints (matching JS charCodeAt for BMP ECharts UTF8Encoding)
std::vector<uint32_t> decodeUtf8Codepoints(const std::string& s) {
    std::vector<uint32_t> out;
    out.reserve(s.size());
    std::size_t i = 0;
    const std::size_t n = s.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80u) {
            out.push_back(c);
            ++i;
        } else if ((c & 0xE0u) == 0xC0u && i + 1 < n) {
            const uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            out.push_back(cp);
            i += 2;
        } else if ((c & 0xF0u) == 0xE0u && i + 2 < n) {
            const uint32_t cp = ((c & 0x0Fu) << 12) |
                                ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
                                (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
            out.push_back(cp);
            i += 3;
        } else if ((c & 0xF8u) == 0xF0u && i + 3 < n) {
            const uint32_t cp = ((c & 0x07u) << 18) |
                                ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 12) |
                                ((static_cast<unsigned char>(s[i + 2]) & 0x3Fu) << 6) |
                                (static_cast<unsigned char>(s[i + 3]) & 0x3Fu);
            out.push_back(cp);
            i += 4;
        } else {
            out.push_back(c);
            ++i;
        }
    }
    return out;
}

// Decode a single ECharts UTF8Encoding compressed ring (mirrors echarts/src/coord/geo/parseGeoJson.ts)
void decodeUtf8Ring(const std::string& encoded, const Option& offsetPair, double scale,
                    std::vector<zr::Vec2>& out) {
    if (!offsetPair.is_array() || offsetPair.size() < 2) return;
    int64_t prevX = static_cast<int64_t>(std::llround(offsetPair[0].get<double>()));
    int64_t prevY = static_cast<int64_t>(std::llround(offsetPair[1].get<double>()));
    const auto cps = decodeUtf8Codepoints(encoded);
    out.reserve(cps.size() / 2);
    for (std::size_t i = 0; i + 1 < cps.size(); i += 2) {
        int64_t x = static_cast<int64_t>(cps[i]) - 64;
        int64_t y = static_cast<int64_t>(cps[i + 1]) - 64;
        x = (x >> 1) ^ -(x & 1);
        y = (y >> 1) ^ -(y & 1);
        x += prevX;
        y += prevY;
        prevX = x;
        prevY = y;
        out.emplace_back(static_cast<float>(static_cast<double>(x) / scale),
                         static_cast<float>(static_cast<double>(y) / scale));
    }
}

void parseRing(const Option& ringJson, std::vector<zr::Vec2>& out) {
    if (!ringJson.is_array()) return;
    for (const auto& pt : ringJson) {
        if (pt.is_array() && pt.size() >= 2 && pt[0].is_number() && pt[1].is_number()) {
            out.emplace_back(pt[0].get<float>(), pt[1].get<float>());
        }
    }
}

void parseGeometry(const Option& geom, bool utf8Encoded, double utf8Scale, GeoRegion& region) {
    if (!geom.is_object()) return;
    const std::string type = geom.value("type", std::string{});
    if (!geom.contains("coordinates") || !geom["coordinates"].is_array()) return;
    const auto& coords = geom["coordinates"];
    const Option* encOffsets = (utf8Encoded && geom.contains("encodeOffsets")) ? &geom["encodeOffsets"] : nullptr;

    if (type == "Polygon") {
        if (!coords.empty()) {
            std::vector<zr::Vec2> poly;
            if (encOffsets && coords[0].is_string() && encOffsets->is_array() && !encOffsets->empty()) {
                decodeUtf8Ring(coords[0].get_ref<const std::string&>(), (*encOffsets)[0], utf8Scale, poly);
            } else {
                parseRing(coords[0], poly);
            }
            if (poly.size() >= 3) region.polygons.push_back(std::move(poly));
        }
    } else if (type == "MultiPolygon") {
        for (std::size_t pi = 0; pi < coords.size(); ++pi) {
            const auto& polyJson = coords[pi];
            if (!polyJson.is_array() || polyJson.empty()) continue;
            std::vector<zr::Vec2> poly;
            if (encOffsets && polyJson[0].is_string() &&
                encOffsets->is_array() && pi < encOffsets->size() &&
                (*encOffsets)[pi].is_array() && !(*encOffsets)[pi].empty()) {
                decodeUtf8Ring(polyJson[0].get_ref<const std::string&>(), (*encOffsets)[pi][0], utf8Scale, poly);
            } else {
                parseRing(polyJson[0], poly);
            }
            if (poly.size() >= 3) region.polygons.push_back(std::move(poly));
        }
    }
}

void computeCentroid(GeoRegion& region, const Option* cpOpt = nullptr) {
    if (cpOpt && cpOpt->is_array() && cpOpt->size() >= 2 && (*cpOpt)[0].is_number() && (*cpOpt)[1].is_number()) {
        region.centroid = {(*cpOpt)[0].get<float>(), (*cpOpt)[1].get<float>()};
        return;
    }
    // Use the signed-area centroid of the largest ring so overseas islands don't pull labels into the ocean
    double bestArea = -1.0;
    zr::Vec2 bestCentroid{0.0f, 0.0f};
    for (const auto& poly : region.polygons) {
        if (poly.size() < 3) continue;
        double a2 = 0.0, cx = 0.0, cy = 0.0;
        const std::size_t n = poly.size();
        for (std::size_t i = 0; i < n; ++i) {
            const auto& p0 = poly[i];
            const auto& p1 = poly[(i + 1) % n];
            const double cr = static_cast<double>(p0.x) * p1.y - static_cast<double>(p1.x) * p0.y;
            a2 += cr;
            cx += (p0.x + p1.x) * cr;
            cy += (p0.y + p1.y) * cr;
        }
        const double area = std::abs(a2) * 0.5;
        if (area > bestArea) {
            bestArea = area;
            if (std::abs(a2) > 1e-9) {
                bestCentroid = {static_cast<float>(cx / (3.0 * a2)), static_cast<float>(cy / (3.0 * a2))};
            } else {
                double sx = 0.0, sy = 0.0;
                for (const auto& p : poly) { sx += p.x; sy += p.y; }
                bestCentroid = {static_cast<float>(sx / n), static_cast<float>(sy / n)};
            }
        }
    }
    region.centroid = bestCentroid;
}

std::string stripChinaSuffix(const std::string& s) {
    static const char* kSuffixes[] = {
        "特别行政区", "维吾尔自治区", "回族自治区", "壮族自治区", "自治区", "省", "市"
    };
    for (const char* suf : kSuffixes) {
        const std::size_t slen = std::char_traits<char>::length(suf);
        if (s.size() > slen && s.compare(s.size() - slen, slen, suf) == 0) {
            return s.substr(0, s.size() - slen);
        }
    }
    return s;
}

} // namespace

zr::Vec2 projectEquirectangular(double lonDeg, double latDeg, double aspectScale) {
    return {static_cast<float>(lonDeg * aspectScale), static_cast<float>(-latDeg)};
}

zr::Vec2 projectMercator(double lonDeg, double latDeg) {
    const double clampedLat = std::clamp(latDeg, -85.0, 85.0);
    const double x = lonDeg * kDegToRad;
    const double y = std::log(std::tan(kPi * 0.25 + clampedLat * kDegToRad * 0.5));
    return {static_cast<float>(x), static_cast<float>(-y)};
}

bool matchGeoRegionName(const std::string& regionName, const std::string& dataName) {
    if (regionName.empty() || dataName.empty()) return false;
    if (regionName == dataName) return true;
    const std::string a = stripChinaSuffix(regionName);
    const std::string b = stripChinaSuffix(dataName);
    return !a.empty() && a == b;
}

GeoMapData parseGeoJson(const Option& geoJson, const std::string& mapName) {
    GeoMapData result;
    result.name = mapName;

    Option root = geoJson;
    if (root.is_string()) {
        try {
            root = Option::parse(root.get_ref<const std::string&>());
        } catch (...) {
            return result;
        }
    }
    if (!root.is_object()) return result;

    const bool utf8Encoded = root.value("UTF8Encoding", false);
    const double utf8Scale = root.value("UTF8Scale", 1024.0);

    const std::string type = root.value("type", std::string{});
    if (type == "FeatureCollection" && root.contains("features") && root["features"].is_array()) {
        for (const auto& feat : root["features"]) {
            if (!feat.is_object()) continue;
            GeoRegion region;
            const Option* cpOpt = nullptr;
            if (feat.contains("properties") && feat["properties"].is_object()) {
                const auto& props = feat["properties"];
                region.name = props.value("name", std::string{});
                if (props.contains("cp")) cpOpt = &props["cp"];
            }
            if (region.name.empty() && feat.contains("id") && feat["id"].is_string()) {
                region.name = feat["id"].get<std::string>();
            }
            if (feat.contains("geometry")) {
                parseGeometry(feat["geometry"], utf8Encoded, utf8Scale, region);
            }
            if (!region.polygons.empty()) {
                computeCentroid(region, cpOpt);
                result.regions.push_back(std::move(region));
            }
        }
    } else if (type == "Feature") {
        GeoRegion region;
        const Option* cpOpt = nullptr;
        if (root.contains("properties") && root["properties"].is_object()) {
            const auto& props = root["properties"];
            region.name = props.value("name", std::string{});
            if (props.contains("cp")) cpOpt = &props["cp"];
        }
        if (root.contains("geometry")) {
            parseGeometry(root["geometry"], utf8Encoded, utf8Scale, region);
        }
        if (!region.polygons.empty()) {
            computeCentroid(region, cpOpt);
            result.regions.push_back(std::move(region));
        }
    } else if (type == "Polygon" || type == "MultiPolygon") {
        GeoRegion region;
        region.name = mapName;
        parseGeometry(root, utf8Encoded, utf8Scale, region);
        if (!region.polygons.empty()) {
            computeCentroid(region, nullptr);
            result.regions.push_back(std::move(region));
        }
    }

    return result;
}

void registerMap(const std::string& mapName, const Option& geoJson) {
    if (mapName.empty()) return;
    GeoMapData parsed = parseGeoJson(geoJson, mapName);
    std::lock_guard<std::mutex> lock(mapRegistryMutex());
    ensureBuiltinsRegisteredLocked();
    mapRegistry()[mapName] = std::move(parsed);
}

const GeoMapData* getRegisteredMap(const std::string& mapName) {
    if (mapName.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(mapRegistryMutex());
    ensureBuiltinsRegisteredLocked();
    auto& reg = mapRegistry();
    if (auto it = reg.find(mapName); it != reg.end()) return &it->second;
    std::string lower = mapName;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (auto it = reg.find(lower); it != reg.end()) return &it->second;
    return nullptr;
}

} // namespace gChart::util
