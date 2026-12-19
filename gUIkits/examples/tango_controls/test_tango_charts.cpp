#include "application.h"

#include <graphics/tango.h>
#include <tui.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>

#include <tinytest.hpp>

namespace {

int sparkline_samples(const tui_buffer_t& buffer) {
    int longest = 0;
    for (int y = 0; y < buffer.height; ++y) {
        int samples = 0;
        for (int x = 0; x < buffer.width; ++x) {
            const auto ch = tui_buffer_at_const(&buffer, x, y)->ch;
            if (ch == 0x00b7 || (ch >= 0x2581 && ch <= 0x2588)) ++samples;
        }
        longest = std::max(longest, samples);
    }
    return longest;
}

int prepare_bar_fill(const tui_buffer_t& buffer) {
    for (int y = 0; y < buffer.height; ++y) {
        std::string text;
        int fill = 0;
        for (int x = 0; x < buffer.width; ++x) {
            const auto& cell = *tui_buffer_at_const(&buffer, x, y);
            text += cell.ch < 128 ? static_cast<char>(cell.ch) : ' ';
            if (std::abs(cell.bg.r - 96) <= 1 && std::abs(cell.bg.g - 193) <= 1 &&
                std::abs(cell.bg.b - 170) <= 1) ++fill;
        }
        if (text.find("Prepare") != std::string::npos) return fill;
    }
    return -1;
}

} // namespace

spec("Tango build queue charts") {
    it("draws job bars and applies the Toad history window on the actual cell buffer") {
        using gUIkits::KeyCode;
        std::unique_ptr<tui_buffer_t, decltype(&tui_buffer_destroy)> buffer(
            tui_buffer_create(104, 24), &tui_buffer_destroy);
        check(buffer != nullptr);
        auto renderer = gUIkits::graphics::tango::create_buffer_renderer(buffer.get());
        tango_demo::Application app(*renderer);
        app.draw(buffer->width, buffer->height);
        check_equal(prepare_bar_fill(*buffer), 0);
        check_equal(sparkline_samples(*buffer), 0);
        const auto contains_glyph = [&](uint32_t glyph) {
            return std::any_of(buffer->cells, buffer->cells + buffer->width * buffer->height,
                               [glyph](const auto& cell) { return cell.ch == glyph; });
        };
        check(contains_glyph(0x25be));
        check(app.input(KeyCode::Enter, 0));
        app.draw(buffer->width, buffer->height);
        check(contains_glyph(0x25b4));
        check(app.input(KeyCode::Escape, 0));

        for (int i = 0; i < 3; ++i) check(app.input(KeyCode::Tab, 0));
        check(app.input(KeyCode::Enter, 0));
        const auto generation = app.active_generation();
        check(generation != 0);
        for (int i = 0; i < 26; ++i) app.tick(generation);
        app.draw(buffer->width, buffer->height);
        check(prepare_bar_fill(*buffer) > 0);
        check_equal(sparkline_samples(*buffer), 24);

        check(app.input(KeyCode::Tab, 0));
        check(app.input(KeyCode::Tab, 0));
        check(app.input(KeyCode::Down, 0));
        app.draw(buffer->width, buffer->height);
        check_equal(sparkline_samples(*buffer), 12);
        check(app.input(KeyCode::Up, 0));
        app.draw(buffer->width, buffer->height);
        check_equal(sparkline_samples(*buffer), 24);

        check(app.input(KeyCode::Tab, static_cast<int>(gUIkits::KeyMod::Shift)));
        check(app.input(KeyCode::Enter, 0));
        app.tick(generation);
        app.draw(buffer->width, buffer->height);
        check_equal(prepare_bar_fill(*buffer), 0);
        check_equal(sparkline_samples(*buffer), 0);
    }
}
