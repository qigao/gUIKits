#pragma once

#include "gChart/core/echarts.h"
#include "gChart/theme/theme.h"
#include "gChart/util/geo_json.h"
#include "gChart/util/types.h"

#include <memory>
#include <string>
#include <string_view>

namespace gChart {

// Register a custom ECharts theme (mirrors echarts.registerTheme)
inline void registerTheme(const std::string& name, const Option& themeOption) {
    theme::registerTheme(name, themeOption);
}

// Register a GeoJSON map (mirrors echarts.registerMap)
inline void registerMap(const std::string& mapName, const Option& geoJson) {
    util::registerMap(mapName, geoJson);
}

// Convenience helper returning shared_ptr<Option> on success (nullptr on error)
inline std::shared_ptr<Option> parse_chart_option(std::string_view jsonText, std::string& error) {
    Option parsed;
    if (!parse_option(jsonText, parsed, error)) return nullptr;
    return std::make_shared<Option>(std::move(parsed));
}

} // namespace gChart
