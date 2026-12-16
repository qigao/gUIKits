/*
 * gUIkits - Main Header
 *
 * Include this single header to use gUIkits.
 * For minimal builds, include only gUIkits/box.h and specific widgets.
 */

#pragma once

// Public API (users need these)
#include "gUIkits/types.h"
#include "gUIkits/event.h"
#include "gUIkits/element.h"
#include "gUIkits/widget.h"
#include "gUIkits/native_canvas_widget.h"
#include "gUIkits/widget_registry.h"
#include "gUIkits/box.h"
#include "gUIkits/binding_runtime.h"
#include "gUIkits/keyed_repeater.h"
#include "gUIkits/virtual_window.h"
#include "gUIkits/view.h"
#include "gUIkits/ui_document.h"
#include "gUIkits/ui_xml.h"
#include "gUIkits/text_value_widget.h"
#include "gUIkits/renderer.h"
#include "gUIkits/render_command.h"
#include "gUIkits/render_frame.h"
#include "gUIkits/view_pipeline.h"
#include "gUIkits/tailwindcss.h"

// Scene Graph (optional, for custom rendering)
#include "gUIkits/group.h"
#include "gUIkits/shapes.h"

// Animation
#include "gUIkits/transition.h"

// Widgets
#include "gUIkits/widgets/label_widget.h"
#include "gUIkits/widgets/button_widget.h"
#include "gUIkits/widgets/input_widget.h"
#include "gUIkits/widgets/checkbox_widget.h"
#include "gUIkits/widgets/radio_widget.h"
#include "gUIkits/widgets/switch_widget.h"
#include "gUIkits/widgets/slider_widget.h"
#include "gUIkits/widgets/progressbar_widget.h"
#include "gUIkits/widgets/select_widget.h"
#include "gUIkits/widgets/dropdown_widget.h"
#include "gUIkits/widgets/tabs_widget.h"
#include "gUIkits/widgets/spinner_widget.h"
#include "gUIkits/widgets/card_widget.h"
#include "gUIkits/widgets/markdown_widget.h"
