#pragma once

#include <infographic/ir/scene_ir.h>

#include <string>

namespace gUIkits {
class Box;
class Element;
class WidgetRegistry;
struct WidgetRegistryError;
}

namespace flex::modules::infographic {

class UnifiedInfographic;

struct InfographicViewOptions {
  float width = 600.0f;
  float height = 500.0f;
  std::string view_id;
  std::string accessible_label = "Infographic";
  GChartSceneBuilder chart_builder = nullptr;
};

struct GuiKitsInfographicResult {
  gUIkits::Element* root = nullptr;
  gUIkits::Element* plot = nullptr;
  std::string error;

  explicit operator bool() const noexcept { return root != nullptr; }
};

/// Registers the interactive XML <infographic source="..." interactive="..."/> widget
/// with CSS/Tailwind theming, per-item hit-testing, PanZoom + gUIkits::motion spring reveal,
/// and bidirectional Toad bindings (bind:value, bind:selected, data-infographic-selection,
/// data-infographic-highlight, data-infographic-action, on:click, on:change).
gUIkits::WidgetRegistryError register_infographic_widget(
    gUIkits::WidgetRegistry& registry,
    GChartSceneBuilder chart_builder = nullptr);

GuiKitsInfographicResult create_guikits_infographic(
    gUIkits::Box& box,
    const UnifiedInfographic& infographic,
    const InfographicViewOptions& options = {});

}  // namespace flex::modules::infographic
