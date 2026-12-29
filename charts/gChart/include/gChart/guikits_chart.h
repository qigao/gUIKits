#pragma once

#include "gChart/util/types.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace gUIkits {
class Box;
class Element;
class Widget;
class WidgetRegistry;
struct WidgetRegistryError;
}

namespace gChart::api {

using ChartSpecResolver =
    std::function<std::shared_ptr<const gChart::Option>(std::string_view)>;

/// Registers a leaf XML <chart spec="..." option="..." theme="..." group="..."/> widget
/// backed directly by gChart::ECharts (and reactive attributes:
/// data-chart-option, data-chart-not-merge, data-chart-action, data-chart-append,
/// data-chart-clear, data-chart-theme, data-chart-group, data-chart-selection,
/// data-chart-selection-series, data-chart-animate, data-chart-duration, data-chart-easing).
/// With motion="progress", the plot follows the element's motion-progress track.
/// Drive its playback group from Toad using data-motion-run/state/seek/rate.
/// The group owns timing and easing, including when animate or duration are present.
gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry,
                                                  ChartSpecResolver resolve);

/// Registers <chart/> for purely script-driven / inline-option apps without a C++ spec catalog.
gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry);

/// Registers all declarative chart widgets: <chart/>, <diagram/> (Mermaid + DOT), and <infographic/>.
gUIkits::WidgetRegistryError register_all_chart_widgets(gUIkits::WidgetRegistry& registry,
                                                        ChartSpecResolver resolve = {});

struct ChartViewOptions {
    float width = 800.0f;
    float height = 600.0f;
    std::string chart_id;
    std::string accessible_label = "Chart";
};

struct GuiKitsChartResult {
    gUIkits::Element* root = nullptr;
    gUIkits::Element* plot = nullptr;
    std::string error;

    explicit operator bool() const noexcept { return root != nullptr; }
};

/**
 * Build a Box-owned chart shell backed directly by ECharts + ZRender.
 */
GuiKitsChartResult create_guikits_chart(
    gUIkits::Box& box,
    const gChart::Option& option,
    const ChartViewOptions& options = {});

/// Create a standalone ECharts plot widget without allocating a Box subtree.
std::unique_ptr<gUIkits::Widget> create_guikits_chart_plot(
    const gChart::Option& option, float width, float height);

enum class PlotUpdate { Created, Unchanged, Appended, Replaced };
// Reconcile a complete snapshot with a standalone plot. Only an unchanged
// series prefix and identical surrounding options qualify for appendData.
PlotUpdate update_guikits_chart_plot(std::unique_ptr<gUIkits::Widget>& plot,
    const gChart::Option& option, float width, float height);

} // namespace gChart::api
