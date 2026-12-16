#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/widget.h>

#include <cmath>
#include <stdexcept>

namespace gChart::api {

namespace {

bool containsImageSymbol(const gChart::Option& node) {
    if (node.is_string()) {
        return node.get_ref<const std::string&>().rfind("image://", 0) == 0;
    }
    if (node.is_object()) {
        if (node.contains("image") && node["image"].is_string()) return true;
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (containsImageSymbol(it.value())) return true;
        }
    } else if (node.is_array()) {
        for (const auto& item : node) {
            if (containsImageSymbol(item)) return true;
        }
    }
    return false;
}

} // namespace

std::unique_ptr<gUIkits::Widget> create_markdown_chart(std::string_view source, float width, float height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) {
        throw std::invalid_argument("Chart dimensions must be finite and positive");
    }
    if (source.size() > 64 * 1024) {
        throw std::length_error("Chart source exceeds 64 KiB");
    }
    if (source.find('\0') != std::string_view::npos) {
        throw std::invalid_argument("Invalid chart source");
    }

    gChart::Option option;
    std::string error;
    if (!gChart::parse_option(source, option, error)) {
        throw std::invalid_argument(error.empty() ? "Expected an ECharts JSON option object" : error);
    }
    if (!option.contains("series") || (option["series"].is_array() && option["series"].empty())) {
        throw std::invalid_argument("Expected at least one ECharts series");
    }
    if (containsImageSymbol(option)) {
        throw std::invalid_argument("Image symbols require an asset-enabled chart host");
    }

    return create_guikits_chart_plot(option, width, height);
}

} // namespace gChart::api
