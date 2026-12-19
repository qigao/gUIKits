#pragma once

#include <graphics/renderer.h>
#include <tui.h>

#include <memory>

namespace gUIkits::graphics::tango {

// Logical layout units per terminal cell.
inline constexpr int cell_width = 8;
inline constexpr int cell_height = 16;

// The terminal is borrowed. The renderer uses its active buffer for each frame.
// The caller owns terminal initialization, input, and presentation.
std::unique_ptr<Renderer> create_renderer(tui_terminal_t* terminal);

// The caller owns the buffer and keeps it alive while the renderer borrows it.
std::unique_ptr<Renderer> create_buffer_renderer(tui_buffer_t* buffer);

} // namespace gUIkits::graphics::tango
