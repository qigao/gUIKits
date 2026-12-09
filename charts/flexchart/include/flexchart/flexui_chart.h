#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace flexUI {
class Box;
class Element;
class WidgetRegistry;
struct WidgetRegistryError;
}

namespace flex::chart {
struct AstChart;
}

namespace flex::modules::chart {

using ChartSpecResolver =
    std::function<std::shared_ptr<const flex::chart::AstChart>(std::string_view)>;

/// Registers a leaf XML <chart spec="..."/> using the host's chart catalog.
flexUI::WidgetRegistryError register_chart_widget(flexUI::WidgetRegistry& registry,
                                                  ChartSpecResolver resolve);

struct ChartViewOptions {
  float width = 800.0f;
  float height = 600.0f;
  std::string chart_id;
  std::string accessible_label = "Chart";
};

struct FlexUiChartResult {
  flexUI::Element* root = nullptr;
  flexUI::Element* plot = nullptr;
  std::string error;

  explicit operator bool() const noexcept { return root != nullptr; }
};

/**
 * Build a Box-owned chart shell and adapt the existing mark renderer tree to
 * flexUI render commands. The AST is copied and never mutated.
 */
FlexUiChartResult create_flexui_chart(
    flexUI::Box& box,
    const flex::chart::AstChart& chart,
    const ChartViewOptions& options = {});

}  // namespace flex::modules::chart
