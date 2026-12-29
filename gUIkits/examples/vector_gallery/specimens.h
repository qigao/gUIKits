#pragma once

#include <gUIkits/core/widget_registry.h>

namespace vector_gallery {

enum class RoughStyle { Sketch, Rough, VeryRough, CrossHatch };

gUIkits::WidgetRegistryError register_specimens(gUIkits::WidgetRegistry &registry);
void set_rough_style(gUIkits::Box &box, RoughStyle style);

} // namespace vector_gallery
