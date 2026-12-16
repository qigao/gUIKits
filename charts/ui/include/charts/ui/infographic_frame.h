#pragma once

#include <memory>
#include <string>

namespace gUIkits {
class Box;
class Element;
class Widget;
}

namespace charts::ui {

struct InfographicFrameOptions {
  std::string title;
  std::string view_id;
  std::string accessible_label = "Infographic";
  float width = 600.0f;
  float height = 500.0f;
};

struct InfographicFrame {
  gUIkits::Element* root = nullptr;
  gUIkits::Element* title = nullptr;
  gUIkits::Element* surface = nullptr;
  gUIkits::Element* plot = nullptr;

  explicit operator bool() const noexcept {
    return root != nullptr && surface != nullptr && plot != nullptr;
  }
};

/// Prepare a single detached XML component containing the shell, optional
/// title and one already-built native Plot widget. It is published to Box only
/// if template compilation, all required slots, layout and widget binding
/// succeed. No BytesVM, browser DOM, or fallback imperative UI path.
InfographicFrame create_infographic_frame_with_plot(
    gUIkits::Box& box, const InfographicFrameOptions& options,
    std::unique_ptr<gUIkits::Widget> prepared_plot);

} // namespace charts::ui
