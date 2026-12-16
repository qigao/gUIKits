#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gChart::util {

struct GeoRegion {
    std::string name;
    // List of polygons, each polygon is a ring of (lon, lat) in degrees
    std::vector<std::vector<zr::Vec2>> polygons;
    zr::Vec2 centroid{0.0f, 0.0f};
};

struct GeoMapData {
    std::string name;
    std::vector<GeoRegion> regions;
};

// Projection helpers (lon, lat deg -> planar x, y)
// Default ECharts GeoJSON projection: equirectangular with aspectScale = 0.75
zr::Vec2 projectEquirectangular(double lonDeg, double latDeg, double aspectScale = 0.75);
// Optional Web Mercator projection
zr::Vec2 projectMercator(double lonDeg, double latDeg);

// Region name matcher (handles exact match and Chinese province short/full aliases)
bool matchGeoRegionName(const std::string& regionName, const std::string& dataName);

// Parse a GeoJSON FeatureCollection / Feature / Polygon / MultiPolygon object or string
// Supports both standard GeoJSON and ECharts UTF8Encoding compressed GeoJSON
GeoMapData parseGeoJson(const Option& geoJson, const std::string& mapName = "");

// Global registered maps (mirrors echarts.registerMap / getMap)
// Includes built-in real "world" and "china" maps from Apache ECharts 6.1.0
void registerMap(const std::string& mapName, const Option& geoJson);
const GeoMapData* getRegisteredMap(const std::string& mapName);

} // namespace gChart::util
