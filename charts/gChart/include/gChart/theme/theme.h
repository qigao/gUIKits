#pragma once

#include "gChart/util/types.h"

#include <string>

namespace gChart::theme {

// Exact ECharts 6.1.0 built-in theme definitions ("default", "dark", "v5")
Option defaultLightTheme();
Option defaultDarkTheme();
Option v5LightTheme();

void registerTheme(const std::string& name, const Option& themeOption);
Option getTheme(const std::string& name);

} // namespace gChart::theme
