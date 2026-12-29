#pragma once

#include <gUIkits/core/widget_registry.h>

#include <array>
#include <memory>

namespace guikits_demo {

struct TimelineClip {
  int start_frame = 0;
  int length_frames = 1;
};

/// Application-owned source of truth; per-widget pointer gesture state is
/// separate and is never serialized into the XML Element tree.
struct TimelineState {
  std::array<TimelineClip, 2> clips{{{8, 10}, {24, 10}}};
};

/// Register a linked native widget into the one application WidgetRegistry.
gUIkits::WidgetRegistryError register_timeline_widget(
    gUIkits::WidgetRegistry &registry, std::shared_ptr<TimelineState> model);

} // namespace guikits_demo
