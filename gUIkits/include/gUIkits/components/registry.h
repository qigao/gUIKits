#pragma once

#include <gUIkits/export.h>

#include <gUIkits/core/widget_registry.h>
#include <initializer_list>

namespace gUIkits { class DesktopCommands; }

namespace gUIkits::components {

enum class Group { Basic, Selection, Collections, Feedback, Content };

// An empty list selects only structural elements. Repeated groups are harmless.
GUIKITS_API WidgetRegistry registry(std::initializer_list<Group> groups);
GUIKITS_API WidgetRegistry standard_registry();

// Adds the desktop family atomically. Pass a separate command table per window.
GUIKITS_API WidgetRegistryError register_desktop_controls(
    WidgetRegistry& registry, std::shared_ptr<DesktopCommands> commands = {});

} // namespace gUIkits::components
