#pragma once

#include <memory>
#include <optional>
#include <vector>
#include <string>
#include <string_view>

namespace gUIkits {
class Box;
class Element;
class Widget;
}

namespace charts::ui {

struct ChartFrameOptions {
  std::string title;
  std::string chart_id;
  std::string accessible_label = "Chart";
  bool create_legend = true;
  bool create_tooltip = true;
};

struct ChartFrame {
  gUIkits::Element* root = nullptr;
  gUIkits::Element* title = nullptr;
  gUIkits::Element* surface = nullptr;
  gUIkits::Element* legend = nullptr;
  gUIkits::Element* tooltip = nullptr;
};

/// Domain data for one legend item; visual tree originates from the XML
/// legend-item component template, not hand-written Element nodes.
struct ChartLegendEntry {
  std::string series;
  std::string label;
  std::string css_color;
};

struct ChartFrameComposition {
  ChartFrame frame;
  gUIkits::Element* plot = nullptr;

  explicit operator bool() const noexcept {
    return frame.root != nullptr && plot != nullptr;
  }
};

struct ChartTooltipState {
  bool active = false;
  std::string text;
  std::optional<float> x;
  std::optional<float> y;
};

ChartFrame create_chart_frame(gUIkits::Box& box,
                              const ChartFrameOptions& options = {});

/// Adopt an already-prepared native plot and all XML-defined legend items in
/// ONE UiDocument detached transaction. No Box Elements are created until
/// the entire chart shell, plot factory and legend forest pass admission.
ChartFrameComposition create_chart_frame_with_plot(
    gUIkits::Box& box, const ChartFrameOptions& options,
    const std::vector<ChartLegendEntry>& legend_entries,
    std::unique_ptr<gUIkits::Widget> prepared_plot,
    float plot_width, float plot_height,
    std::string_view renderer);

gUIkits::Element* create_chart_legend_item(gUIkits::Box& box,
                                          ChartFrame& frame,
                                          std::string_view series,
                                          std::string_view label,
                                          std::string_view css_color = {});

void set_chart_legend_highlighted(gUIkits::Element& item, bool highlighted);
void set_chart_tooltip_state(ChartFrame& frame,
                             const ChartTooltipState& state);

}  // namespace charts::ui
