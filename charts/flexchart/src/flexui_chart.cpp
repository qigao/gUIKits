#include <flexchart/flexui_chart.h>

#include "chart_component_internal.h"

#include <charts/ui/chart_frame.h>
#include <charts/ui/flex_node_plot_widget.h>
#include <flexUI/computed_style.h>
#include <flexUI/element.h>
#include <flexUI/render_command.h>
#include <flexUI/widget_registry.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace flex::modules::chart {
namespace {

namespace domain = flex::chart;
using flexUI::Element;

constexpr std::size_t max_rows_bytes = 16 * 1024;
constexpr std::size_t max_rows = 256;
constexpr std::size_t max_columns = 32;
constexpr float min_plot_extent = 180.0f;

struct Plot {
  std::unique_ptr<flexUI::Widget> widget;
  domain::ChartPlotMetadata metadata;
};

Plot build_plot(const domain::AstChart& source, float width, float height,
                const domain::ChartComponentBuildOptions& options) {
  auto spec = std::make_shared<domain::AstChart>(source);
  spec->width = std::to_string(width) + "px";
  spec->height = std::to_string(height) + "px";
  auto instance = flex::Instance::create(width, height);
  Plot plot;
  auto build_options = options;
  build_options.metadata = &plot.metadata;
  auto* group = domain::ChartComponent::build(spec, *instance, build_options);
  if (!group) throw std::runtime_error("FlexChart mark renderer returned no plot");
  plot.widget = charts::ui::create_flex_node_plot_widget(instance, group, width, height);
  return plot;
}

std::string css_color(flex::Color color) {
  const auto byte = [](float value) {
    return static_cast<unsigned>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
  };
  char hex[8];
  std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", byte(color.r), byte(color.g), byte(color.b));
  return hex;
}

domain::AstChart replace_rows(const domain::AstChart& spec, const std::string& dataset,
                              std::string_view payload) {
  const auto source = std::find_if(spec.datasets.begin(), spec.datasets.end(),
      [&](const auto& data) { return data->name == dataset; });
  if (source == spec.datasets.end() || !(*source)->expr.empty() ||
      !(*source)->source.empty()) {
    throw std::invalid_argument("Chart data updates require a named inline dataset");
  }
  if (payload.size() > max_rows_bytes) {
    throw std::invalid_argument("Chart data exceeds the input byte limit");
  }
  // Scalar values in flat rows are the only admitted shape.
  const auto rows = nlohmann::json::parse(payload, [](int depth, auto, auto&) {
    if (depth > 3) throw std::invalid_argument("Chart rows must contain scalar values");
    return true;
  });
  if (!rows.is_array() || rows.size() > max_rows) {
    throw std::invalid_argument("Chart data must be an array of at most 256 rows");
  }

  auto replacement = std::make_shared<domain::AstData>(**source);
  replacement->inline_values.clear();
  std::map<std::string, std::size_t> schema;
  std::unordered_set<std::string> ids;
  for (const auto& row : rows) {
    if (!row.is_object() || row.empty() || row.size() > max_columns ||
        (!schema.empty() && row.size() != schema.size())) {
      throw std::invalid_argument("Chart rows must have the same non-empty fields");
    }
    const bool first = replacement->inline_values.empty();
    for (auto field = row.begin(); field != row.end(); ++field) {
      const auto& value = field.value();
      domain::AstValue scalar;
      if (value.is_number()) {
        const auto number = value.get<double>();
        if (!std::isfinite(number) || std::abs(number) > (std::numeric_limits<float>::max)()) {
          throw std::invalid_argument("Chart numbers must fit the plot coordinate range");
        }
        scalar = number;
      } else if (value.is_string()) {
        scalar = value.get<std::string>();
      } else if (value.is_boolean()) {
        scalar = value.get<bool>();
      } else {
        throw std::invalid_argument("Chart fields must be finite numbers, strings or booleans");
      }
      const auto declared = schema.find(field.key());
      if (field.key().empty() || (!first &&
          (declared == schema.end() || declared->second != scalar.index()))) {
        throw std::invalid_argument("Chart rows must agree on field names and types");
      }
      if (first) schema.emplace(field.key(), scalar.index());
      if (field.key() == "id") {
        const auto id = domain::get_string_val(scalar);
        if (id.empty() || !ids.emplace(id).second) {
          throw std::invalid_argument("Chart row IDs must be non-empty and unique");
        }
      }
      replacement->inline_values.emplace_back(field.key());
      replacement->inline_values.push_back(std::move(scalar));
    }
  }
  // Preserve the data schema declared by the chart when the source has rows.
  if (!rows.empty() && (*source)->inline_values.size() >= 2) {
    const auto& values = (*source)->inline_values;
    const auto& first = std::get<std::string>(values.front());
    for (std::size_t index = 0; index + 1 < values.size(); index += 2) {
      const auto& key = std::get<std::string>(values[index]);
      if (index && key == first) break;
      const auto& old_value = values[index + 1];
      // Existing DSL parsers retain scalar spelling as strings, including numbers.
      const auto declared = schema.find(key);
      if (declared == schema.end() || (!std::holds_alternative<std::string>(old_value) &&
          declared->second != old_value.index())) {
        throw std::invalid_argument("Chart row field does not match the inline dataset: " + key);
      }
    }
  }
  auto result = spec;
  result.datasets[static_cast<std::size_t>(source - spec.datasets.begin())] =
      std::move(replacement);
  return result;
}

class ChartPlotWidget final : public flexUI::Widget {
public:
  ChartPlotWidget(domain::AstChart spec, float width, float height, std::string dataset,
                  bool standalone)
      : spec_(std::move(spec)), view_width_(width), view_height_(height),
        dataset_(std::move(dataset)), standalone_(standalone) {
    options_.show_title = standalone_;
    options_.show_legend = standalone_;
    options_.animate = false;
    width_ = (std::max)(width, min_plot_extent);
    height_ = (std::max)(height, min_plot_extent);
    plot_ = build_plot(spec_, width_, height_, options_);
  }

  const domain::ChartPlotMetadata& metadata() const { return plot_.metadata; }

  const char* type_name() const override { return "ChartPlotWidget"; }
  bool needs_frame_update(const Element&) const override { return false; }

  bool measure_intrinsic_size(const Element&, float, float, float& width,
                              float& height) const override {
    width = view_width_;
    height = view_height_;
    return true;
  }

  void emit_render_commands(const Element& element,
                            flexUI::RenderCommandList& commands) override {
    refresh(element);
    commands.save();
    commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
    plot_.widget->emit_render_commands(element, commands);
    if (const auto* selected = element.attribute("data-chart-selection"); selected && !selected->empty()) {
      const auto scale = plot_scale(element);
      for (const auto& item : plot_.metadata.data) {
        if (*selected != item.id) continue;
        const auto bounds = item.node->world_bounds();
        commands.draw_rect((element.width() - width_ * scale) / 2.0f + bounds.x * scale,
                           (element.height() - height_ * scale) / 2.0f + bounds.y * scale,
                           bounds.width * scale, bounds.height * scale, 0.0f,
                           flex::Paint{}, flex::Paint::solid(options_.axis_color), 2.0f);
      }
    }
    commands.restore();
  }

  std::optional<flexUI::UiActivatedItem> activated_item(
      const Element& element, const flexUI::Event& event) const override {
    const auto scale = plot_scale(element);
    if (scale <= 0.0f) return std::nullopt;
    const float x = (event.x - element.absolute_x() -
                     (element.width() - width_ * scale) / 2.0f) / scale;
    const float y = (event.y - element.absolute_y() -
                     (element.height() - height_ * scale) / 2.0f) / scale;
    for (auto it = plot_.metadata.data.rbegin(); it != plot_.metadata.data.rend(); ++it) {
      if (it->node->world_bounds().contains(x, y)) {
        return flexUI::UiActivatedItem{it->id, it->series, it->value};
      }
    }
    return std::nullopt;
  }

  void sync_host_semantics_for_layout(Element& element) override { refresh(element); }

private:
  float plot_scale(const Element& element) const {
    return (std::min)(element.width() / width_, element.height() / height_);
  }

  void refresh(const Element& element) {
    if (element.width() <= 0.0f || element.height() <= 0.0f) return;
    const float width = (std::max)(element.width(), min_plot_extent);
    const float height = (std::max)(element.height(), min_plot_extent);
    auto options = options_;
    if (const auto* style = element.computed_style) {
      const domain::ChartComponentBuildOptions defaults;
      options.accent = style->get_variable_color(flex::Symbol("--chart-accent"), defaults.accent);
      options.axis_color = style->get_variable_color(flex::Symbol("--chart-axis-color"), defaults.axis_color);
      options.title_color = style->text_color;
      options.font_family = style->font_family;
    }

    std::optional<domain::AstChart> candidate;
    bool changed = false;
    if (standalone_) {
      const auto* rows = element.attribute("data-chart-rows");
      const std::string_view payload = rows ? std::string_view(*rows) : std::string_view{};
      if (payload != attempted_rows_) {
        attempted_rows_ = payload;
        try {
          candidate = payload.empty() ? spec_ : replace_rows(spec_, dataset_, payload);
          changed = true;
        } catch (const std::exception& error) {
          set_host_attribute("data-chart-error", error.what());
        }
      }
    }
    if (!changed && width == width_ && height == height_ && options.accent == options_.accent &&
        options.axis_color == options_.axis_color && options.title_color == options_.title_color &&
        options.font_family == options_.font_family) return;

    try {
      auto next = build_plot(candidate ? *candidate : data_ ? *data_ : spec_, width, height, options);
      plot_ = std::move(next);
      width_ = width;
      height_ = height;
      options_ = options;
      if (changed) {
        data_ = std::move(candidate);
        clear_host_attribute("data-chart-error");
      }
    } catch (const std::exception& error) {
      set_host_attribute("data-chart-error", error.what());
    }
  }

  domain::AstChart spec_;
  std::optional<domain::AstChart> data_;
  float view_width_, view_height_;
  std::string dataset_;
  bool standalone_;
  std::string attempted_rows_;
  float width_, height_;
  domain::ChartComponentBuildOptions options_;
  Plot plot_;
};

const std::string& property(const flexUI::UiNodeDefinition& node, const char* name) {
  static const std::string empty;
  const auto it = node.properties.find(name);
  return it == node.properties.end() ? empty : std::get<std::string>(it->second);
}

}  // namespace

flexUI::WidgetRegistryError register_chart_widget(flexUI::WidgetRegistry& registry,
                                                  ChartSpecResolver resolve) {
  if (!resolve) return {flexUI::WidgetRegistryErrorCode::InvalidFactory,
                        "Chart requires a host specification resolver"};
  flexUI::UiNodeDescriptor schema;
  schema.kind = flexUI::UiNodeKind::Widget;
  schema.content = flexUI::UiContentModel::Empty;
  schema.properties = {{"spec", flexUI::UiPropertyKind::String, true},
                       {"dataset", flexUI::UiPropertyKind::String, false}};
  return registry.register_widget("chart",
      [resolve = std::move(resolve)](const flexUI::UiNodeDefinition& node) {
        const auto& name = property(node, "spec");
        const auto spec = name.empty() ? nullptr : resolve(name);
        if (!spec) throw std::invalid_argument("Unknown chart specification: " + name);
        auto dataset = property(node, "dataset");
        if (dataset.empty() && spec->datasets.size() == 1) dataset = spec->datasets.front()->name;
        if (!dataset.empty() && std::none_of(spec->datasets.begin(), spec->datasets.end(),
            [&](const auto& data) { return data->name == dataset; })) {
          throw std::invalid_argument("Unknown chart dataset: " + dataset);
        }
        return std::make_unique<ChartPlotWidget>(*spec, 480.0f, 280.0f, std::move(dataset), true);
      }, std::move(schema));
}

FlexUiChartResult create_flexui_chart(
    flexUI::Box& box, const domain::AstChart& chart, const ChartViewOptions& options) {
  if (!std::isfinite(options.width) || !std::isfinite(options.height) ||
      options.width <= 0.0f || options.height <= 0.0f) {
    return {nullptr, nullptr, "FlexChart view dimensions must be finite and positive"};
  }
  if (options.accessible_label.empty()) {
    return {nullptr, nullptr, "FlexChart accessible label must not be empty"};
  }

  try {
    auto plot = std::make_unique<ChartPlotWidget>(chart, options.width, options.height,
                                                  std::string{}, false);
    std::vector<charts::ui::ChartLegendEntry> legends;
    for (const auto& [series, color] : plot->metadata().series) {
      auto value = css_color(color);
      if (legends.empty() && color == domain::ChartComponentBuildOptions{}.accent) {
        value = "var(--chart-accent, " + value + ")";
      }
      legends.push_back({series, series, std::move(value)});
    }

    charts::ui::ChartFrameOptions frame_options;
    frame_options.title = chart.title;
    frame_options.chart_id = options.chart_id;
    frame_options.accessible_label = options.accessible_label;
    const auto assembled = charts::ui::create_chart_frame_with_plot(
        box, frame_options, legends, std::move(plot),
        options.width, options.height, "flexchart");
    return {assembled.frame.root, assembled.plot, {}};
  } catch (const std::exception& error) {
    return {nullptr, nullptr, error.what()};
  }
}

}  // namespace flex::modules::chart
