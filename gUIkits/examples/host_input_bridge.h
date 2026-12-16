#ifndef GUIKITS_EXAMPLES_HOST_INPUT_BRIDGE_H
#define GUIKITS_EXAMPLES_HOST_INPUT_BRIDGE_H

#include <gUIkits/host_bridge.h>

namespace guikits_examples {

using gUIkits::host::box_wants_text_input;
using gUIkits::host::clear_focus;
using gUIkits::host::clear_focus_and_capture;
using gUIkits::host::clear_mouse_capture;
using gUIkits::host::dispatch_composition_end_if_focused;
using gUIkits::host::dispatch_composition_start_if_focused;
using gUIkits::host::dispatch_composition_update_if_focused;
using gUIkits::host::dispatch_text_input_if_focused;
using gUIkits::host::focused_text_input_element;
using gUIkits::host::focused_text_input_caret_anchor;
using gUIkits::host::sync_mouse_capture;

}  // namespace guikits_examples

#endif // GUIKITS_EXAMPLES_HOST_INPUT_BRIDGE_H
