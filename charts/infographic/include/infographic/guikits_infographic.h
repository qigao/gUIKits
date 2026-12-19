#pragma once

#include <infographic/ir/scene_ir.h>

#include <string>

namespace gUIkits {
class Box;
class Element;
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

GuiKitsInfographicResult create_guikits_infographic(
    gUIkits::Box& box,
    const UnifiedInfographic& infographic,
    const InfographicViewOptions& options = {});

}  // namespace flex::modules::infographic
