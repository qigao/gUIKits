#pragma once

#include "gChart/core/echarts.h"
#include "gChart/theme/theme.h"
#include "gChart/util/geo_json.h"
#include "gChart/util/types.h"

#include <string>

namespace gChart {

// Register a custom ECharts theme (mirrors echarts.registerTheme)
inline void registerTheme(const std::string& name, const Option& themeOption) {
    theme::registerTheme(name, themeOption);
}

// Register a GeoJSON map (mirrors echarts.registerMap)
inline void registerMap(const std::string& mapName, const Option& geoJson) {
    util::registerMap(mapName, geoJson);
}

} // namespace gChart
