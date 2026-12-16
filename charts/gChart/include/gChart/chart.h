#pragma once

#include "gChart/gChart.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gcanvas {
class Context;
}
namespace gUIkits {
class RenderCommandList;
}

namespace gChart::api {

struct ParseResult {
    bool success = false;
    std::string error;
    std::shared_ptr<gChart::Option> option;

    bool has_error() const { return !success; }
    std::string get_error() const { return error; }
};

struct Theme {
    std::string background_color = "transparent";
    std::string primary_color = "#5070dd";
    std::string secondary_color = "#b6d634";
    std::string text_color = "#3c3c41";
    std::string grid_color = "#dbdee4";
    std::string font_family = "sans-serif";
    int font_size = 12;
    float line_width = 2.0f;
    std::vector<std::string> palette = {
        "#5070dd", "#b6d634", "#505372", "#ff994d", "#0ca8df",
        "#ffd10a", "#fb628b", "#785db0", "#3fbe95"
    };

    gChart::Option to_echarts_theme() const;

    static Theme light();
    static Theme dark();
    static Theme modern();
};

class Chart {
public:
    Chart();
    ~Chart();

    ParseResult parse(std::string_view json_source);

    // Direct native gCanvas rendering (zero gUIkits / scene overhead)
    void paint(const gChart::Option& option, ::gcanvas::Context& context,
               float width = 800.0f, float height = 600.0f);
    void paint(std::string_view json_source, ::gcanvas::Context& context,
               float width = 800.0f, float height = 600.0f);

    // Direct gUIkits RenderCommandList rendering
    void paint(const gChart::Option& option, gUIkits::RenderCommandList& commands,
               float width = 800.0f, float height = 600.0f);

    // Standalone SVG rendering
    std::string to_svg(const gChart::Option& option, float width = 800.0f, float height = 600.0f);
    std::string to_svg(std::string_view json_source, float width = 800.0f, float height = 600.0f);

    void set_theme(const Theme& theme);
    const Theme& get_theme() const;

private:
    Theme theme_;
};

} // namespace gChart::api
