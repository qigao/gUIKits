#include "gChart/theme/theme.h"
#include "gChart/theme/tokens.h"

#include <mutex>
#include <unordered_map>

namespace gChart::theme {

namespace {

std::mutex& themeMutex() {
    static std::mutex m;
    return m;
}

std::unordered_map<std::string, Option>& themeRegistry() {
    static std::unordered_map<std::string, Option> reg;
    return reg;
}

Option buildThemeFromTokens(const ColorTokens& t, bool isDark) {
    return Option{
        {"darkMode", isDark},
        {"color", t.palette},
        {"backgroundColor", isDark ? t.background : "transparent"},
        {"textStyle", {
            {"color", t.secondary},
            {"fontFamily", "sans-serif"},
            {"fontSize", 12}
        }},
        {"title", {
            {"textStyle", {{"color", t.primary}, {"fontSize", 18}, {"fontWeight", "bold"}}},
            {"subtextStyle", {{"color", t.quaternary}, {"fontSize", 12}}}
        }},
        {"legend", {
            {"textStyle", {{"color", t.secondary}, {"fontSize", 12}}}
        }},
        {"tooltip", {
            {"backgroundColor", isDark ? "rgba(35,35,40,0.92)" : "rgba(255,255,255,0.95)"},
            {"borderColor", t.border},
            {"textStyle", {{"color", t.primary}, {"fontSize", 12}}}
        }},
        {"axisLineColor", t.axisLine},
        {"axisLabelColor", t.axisLabel},
        {"splitLineColor", t.axisSplitLine},
        {"borderColor", t.border},
        {"highlightColor", t.highlight}
    };
}

} // namespace

Option defaultLightTheme() {
    return buildThemeFromTokens(lightTokens(), false);
}

Option defaultDarkTheme() {
    return buildThemeFromTokens(darkTokens(), true);
}

Option v5LightTheme() {
    Option t = defaultLightTheme();
    t["color"] = Option::array({
        "#5470c6", "#91cc75", "#fac858", "#ee6666", "#73c0de",
        "#3ba272", "#fc8452", "#9a60b4", "#ea7ccc"
    });
    return t;
}

void registerTheme(const std::string& name, const Option& themeOption) {
    if (name.empty()) return;
    std::lock_guard<std::mutex> lock(themeMutex());
    themeRegistry()[name] = themeOption;
}

Option getTheme(const std::string& name) {
    if (name.empty() || name == "default" || name == "light") return defaultLightTheme();
    if (name == "dark") return defaultDarkTheme();
    if (name == "v5") return v5LightTheme();
    {
        std::lock_guard<std::mutex> lock(themeMutex());
        auto it = themeRegistry().find(name);
        if (it != themeRegistry().end()) return it->second;
    }

    // Built-in official ECharts theme presets (mirrors echarts/theme/*.js)
    auto makePreset = [](const std::vector<std::string>& pal, const std::string& bg = "transparent",
                         const std::string& titleCol = "") {
        Option t = defaultLightTheme();
        t["color"] = pal;
        if (!bg.empty()) t["backgroundColor"] = bg;
        if (!titleCol.empty()) t["title"]["textStyle"]["color"] = titleCol;
        return t;
    };
    if (name == "vintage") {
        return makePreset({"#d87c7c", "#919e8b", "#d7ab82", "#6e7074", "#61a0a8",
                           "#efa18d", "#787464", "#cc7e63", "#724e58", "#4b565b"},
                          "#fef8ef", "#333333");
    }
    if (name == "macarons") {
        return makePreset({"#2ec7c9", "#b6a2de", "#5ab1ef", "#ffb980", "#d87a80",
                           "#8d98b3", "#e5cf0d", "#97b552", "#95706d", "#dc69aa"},
                          "transparent", "#008acd");
    }
    if (name == "infographic") {
        return makePreset({"#c1232b", "#27727b", "#fcce10", "#e87c25", "#b5c334",
                           "#fe8463", "#9bca63", "#fad860", "#f3a43b", "#60c0dd"},
                          "transparent", "#27727b");
    }
    if (name == "shine") {
        return makePreset({"#c12e34", "#e6b600", "#0098d9", "#2b821d", "#005eaa",
                           "#339ca8", "#cda819", "#32a487"},
                          "transparent", "#333333");
    }
    if (name == "roma") {
        return makePreset({"#e01f54", "#001852", "#f5e8c8", "#b8d2c7", "#c6b38e",
                           "#a4d8c2", "#f3d999", "#d3758f", "#dcc392", "#2e4783"},
                          "transparent", "#333333");
    }
    if (name == "walden") {
        return makePreset({"#3fb1e3", "#6be6c1", "#626c91", "#a0a7e6", "#c4ebad", "#96dee8"},
                          "transparent", "#666666");
    }
    if (name == "westeros") {
        return makePreset({"#516b91", "#59c4e6", "#edafda", "#93b7e3", "#a5e7f0", "#cbb0e3"},
                          "transparent", "#516b91");
    }
    if (name == "essos") {
        return makePreset({"#893448", "#d95850", "#eb8146", "#ffb248", "#f2d643", "#ebdba4"},
                          "rgba(242,234,191,0.15)", "#893448");
    }
    return defaultLightTheme();
}

} // namespace gChart::theme
