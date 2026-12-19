#include "progress_history.h"

#include <gUIkits/computed_style.h>
#include <gUIkits/element.h>
#include <gUIkits/render_command.h>
#include <graphics/tango.h>

#include <algorithm>
#include <string>
#include <utility>

namespace tango_demo {
namespace {

constexpr std::size_t capacity = 24;
constexpr std::size_t short_window = 12;
constexpr const char* levels[] = {"·", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};

} // namespace

void ProgressHistoryWidget::append(int percent) {
    if (samples_.size() == capacity) samples_.pop_front();
    samples_.push_back(std::clamp(percent, 0, 100));
    if (auto* element = host_element()) element->mark_paint_dirty();
}

void ProgressHistoryWidget::clear() {
    if (samples_.empty()) return;
    samples_.clear();
    if (auto* element = host_element()) element->mark_paint_dirty();
}

void ProgressHistoryWidget::emit_render_commands(const gUIkits::Element& element,
                                                  gUIkits::RenderCommandList& commands) {
    if (!element.computed_style || element.width() < gUIkits::graphics::tango::cell_width) return;
    const auto& style = *element.computed_style;
    if (samples_.empty()) {
        commands.draw_text("No progress samples yet", 0, 0, "", style.font_size, false, style.text_color);
        return;
    }

    const auto window = style.get_variable_float("--chart-samples", capacity) == short_window
        ? short_window : capacity;
    const auto visible = std::min(samples_.size(), window);
    const auto columns = static_cast<std::size_t>(element.width() / gUIkits::graphics::tango::cell_width);
    const auto count = std::min(visible, columns);
    const auto first = samples_.size() - visible;
    std::string text;
    for (std::size_t i = 0; i < count; ++i) {
        const auto offset = count == 1 ? visible - 1 : i * (visible - 1) / (count - 1);
        const int level = (samples_[first + offset] * 8 + 99) / 100;
        text += levels[level];
    }
    commands.draw_text(std::move(text), 0, 0, "", style.font_size, false,
                       style.get_variable_color("--chart-accent", style.text_color));
}

} // namespace tango_demo
