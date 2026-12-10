#pragma once

#include <flexUI/widget_registry.h>

namespace vector_gallery {

enum class RoughStyle { Sketch, Rough, VeryRough, CrossHatch };

flexUI::WidgetRegistryError register_specimens(flexUI::WidgetRegistry &registry);
void set_rough_style(flexUI::Box &box, RoughStyle style);

} // namespace vector_gallery
