#include "gChart/chart.h"

#include <stdexcept>

namespace gChart::api {

gChart::Option Theme::to_echarts_theme() const {
    return gChart::Option{
        {"backgroundColor", background_color},
        {"color", palette},
        {"textStyle", {
            {"color", text_color},
            {"fontFamily", font_family},
            {"fontSize", font_size}
        }},
        {"axisLineColor", grid_color},
        {"axisLabelColor", text_color},
        {"splitLineColor", grid_color}
    };
}

Theme Theme::light() { return Theme{}; }

Theme Theme::dark() {
    Theme t;
    t.background_color = "#100c2a";
    t.text_color = "#e8ebf0";
    t.grid_color = "#303034";
    return t;
}

Theme Theme::modern() {
    Theme t;
    t.background_color = "#f8f9fa";
    t.primary_color = "#5070dd";
    t.text_color = "#212529";
    t.font_family = "Inter, system-ui, sans-serif";
    return t;
}

Chart::Chart() : theme_(Theme::light()) {}
Chart::~Chart() = default;

ParseResult Chart::parse(std::string_view json_source) {
    ParseResult result;
    gChart::Option parsed;
    if (gChart::parse_option(json_source, parsed, result.error)) {
        result.option = std::make_shared<gChart::Option>(std::move(parsed));
        result.success = true;
    } else {
        result.success = false;
    }
    return result;
}

void Chart::paint(const gChart::Option& option, ::gcanvas::Context& context,
                  float width, float height) {
    gChart::ECharts ec(width, height);
    ec.setTheme(theme_.to_echarts_theme());
    ec.setOption(option, true);
    ec.paint(context);
}

void Chart::paint(std::string_view json_source, ::gcanvas::Context& context,
                  float width, float height) {
    auto res = parse(json_source);
    if (!res.success || !res.option) {
        throw std::invalid_argument("gChart parse error: " + res.error);
    }
    paint(*res.option, context, width, height);
}

void Chart::paint(const gChart::Option& option, gUIkits::RenderCommandList& commands,
                  float width, float height) {
    gChart::ECharts ec(width, height);
    ec.setTheme(theme_.to_echarts_theme());
    ec.setOption(option, true);
    ec.paint(commands);
}

std::string Chart::to_svg(const gChart::Option& option, float width, float height) {
    gChart::ECharts ec(width, height);
    ec.setTheme(theme_.to_echarts_theme());
    ec.setOption(option, true);
    return ec.toSvg();
}

std::string Chart::to_svg(std::string_view json_source, float width, float height) {
    auto res = parse(json_source);
    if (!res.success || !res.option) {
        throw std::invalid_argument("gChart parse error: " + res.error);
    }
    return to_svg(*res.option, width, height);
}

void Chart::set_theme(const Theme& theme) { theme_ = theme; }
const Theme& Chart::get_theme() const { return theme_; }

} // namespace gChart::api
