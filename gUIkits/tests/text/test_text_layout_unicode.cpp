#include <tinytest.hpp>
#include "../test_support.h"
#include <gUIkits/text_layout.h>
#include <gUIkits/text_util.h>
#include <gUIkits/components/markdown_viewport.h>
#include "../../src/text/text_layout_internal.h"
#include <gUIkits/render_command.h>
#include <stdexcept>
#include <variant>
using namespace gUIkits;

spec("Text fallback measurement uses Unicode grapheme spacing units") {
  it("counts combining sequences as one letter-spacing unit") {
    ComputedStyle base;
    base.font_size = 10.0f;

    ComputedStyle spaced = base;
    spaced.letter_spacing = 4.0f;

    const std::string text = std::string("e") + "\xCC\x81" + "X";
    const float natural = approximate_text_width(&base, text);
    const float with_spacing = approximate_text_width(&spaced, text);

    check(approx_eq(with_spacing - natural, 4.0f, 0.001f));
  }

  it("does not scale non-ASCII fallback width by UTF-8 byte length") {
    ComputedStyle style;
    style.font_size = 10.0f;

    const float ascii = approximate_text_width(&style, "A");
    const float cjk =
        approximate_text_width(&style, "\xE4\xB8\xAD");
    const float combining =
        approximate_text_width(&style, std::string("e") + "\xCC\x81");

    check(approx_eq(cjk, ascii, 0.001f));
    check(approx_eq(combining, ascii, 0.001f));
  }

  it("measures an emoji ZWJ sequence as one grapheme fallback unit") {
    ComputedStyle style;
    style.font_size = 10.0f;
    const std::string woman_technologist =
        "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB";

    check(approx_eq(
        approximate_segmented_text_width(&style, woman_technologist),
        10.0f, 0.001f));
  }

  it("applies word spacing to Unicode White_Space graphemes") {
    ComputedStyle base;
    base.font_size = 10.0f;

    ComputedStyle spaced = base;
    spaced.word_spacing = 8.0f;

    const std::string text = std::string("A") + "\xC2\xA0" + "B";
    const float natural = approximate_text_width(&base, text);
    const float with_spacing = approximate_text_width(&spaced, text);

    check(approx_eq(with_spacing - natural, 8.0f, 0.001f));
  }
}

spec("Unicode segmented text command spacing") {
  it("uses the measured emoji run for wrapping and both painting paths") {
    const std::string emoji = u8"👩🏽‍💻";
    ScopedTextMeasurer measured([](void*, const std::string& text, const std::string& face,
                                   float, bool, float& width) {
      width = face == get_emoji_font_name() && text == u8"👩🏽‍💻" ? 48.f : 12.f;
      return true;
    }, nullptr);
    ComputedStyle style;
    style.font_size = 16;
    check_within(approximate_text_width(&style, emoji + "A"), 60.f, .001f);
    const auto block = layout_text_block(&style, emoji + "A", 0, 0, 100, 48, Color{});
    RenderCommandList commands(graphics::RendererCapabilities{});
    emit_text_block(commands, block);
    auto width = emit_segmented_text_line(commands, &style, emoji + "A", 0, 0, Color{}, false);
    check_within(width, 60.f, .001f);
    check_equal(commands.commands().size(), std::size_t{4});
    if (commands.commands().size() != 4) return;
    for (auto offset : {0, 2}) {
      const auto& prefix = std::get<DrawTextCommand>(commands.commands()[offset]);
      const auto& suffix = std::get<DrawTextCommand>(commands.commands()[offset + 1]);
      check_within(suffix.x - prefix.x, 48.f, .001f);
    }
  }

  it("advances a Markdown text block by one em per complete emoji") {
    const std::string emoji = u8"👩🏽‍💻🇸🇬👍🏽❤️1️⃣";
    ComputedStyle style;
    style.font_size = 16;
    const auto block = layout_text_block(&style, emoji + "after", 0, 0, 500, 40, Color{});
    check_within(approximate_text_width(&style, emoji), 80.0f, 0.001f);
    check_within(approximate_text_width(&style, emoji + "after"),
                 80.0f + approximate_text_width(&style, "after"), 0.001f);
    RenderCommandList commands(graphics::RendererCapabilities{});
    emit_text_block(commands, block);
    check_equal(commands.commands().size(), std::size_t{2});
    if (commands.commands().size() != 2) return;
    const auto& prefix = std::get<DrawTextCommand>(commands.commands()[0]);
    const auto& suffix = std::get<DrawTextCommand>(commands.commands()[1]);
    check_equal(prefix.text, emoji);
    check(prefix.font == get_emoji_font_name());
    check_equal(suffix.text, "after");
    check_within(suffix.x - prefix.x, 80.0f, 0.001f);
  }

  it("advances past Unicode whitespace without emitting its bytes as a separate glyph") {
    ComputedStyle style;
    style.font_size = 10.0f;
    style.word_spacing = 8.0f;
    const std::string text = std::string("A") + "\xC2\xA0" + "B";
    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    const float advance = emit_segmented_text_line(
        commands, &style, text, 2.0f, 20.0f, Color{0, 0, 0, 1}, false);
    check_within(advance, approximate_segmented_text_width(&style, text), 0.001f);
    check_equal(commands.commands().size(), std::size_t{2});
    const auto* first = std::get_if<DrawTextCommand>(&commands.commands()[0]);
    const auto* second = std::get_if<DrawTextCommand>(&commands.commands()[1]);
    check_not_null(first);
    check_not_null(second);
    if (!first || !second) return;
    check_equal(first->text, "A");
    check_equal(second->text, "B");
    ComputedStyle base = style;
    base.word_spacing = 0.0f;
    const float expected_x = 2.0f + approximate_text_width(&base, "A") +
        approximate_text_width(&base, "\xC2\xA0") + 8.0f;
    check_within(second->x, expected_x, 0.001f);
  }

  it("rejects malformed suffixes in both approximate width entry points") {
    ComputedStyle style;
    const std::string text = std::string("A") + "\xED\xA0\x80";
    check_throws_as(approximate_text_width(&style, text), std::invalid_argument);
    check_throws_as(approximate_segmented_text_width(&style, text), std::invalid_argument);
  }
}

namespace {
struct Measurements {
  size_t calls = 0;
  size_t bytes = 0;
};

bool measure_cells(void* user, const std::string& text, const std::string&, float size,
                   bool, float& width) {
  auto& stats = *static_cast<Measurements*>(user);
  ++stats.calls;
  stats.bytes += text.size();
  width = static_cast<float>(text.size()) * size;
  return true;
}
}

spec("Bounded line fitting and reuse") {
  it("avoids measuring every prefix or every remaining suffix") {
    ComputedStyle style;
    style.font_size = 1;
    style.overflow_wrap = OverflowWrap::Anywhere;
    const std::string text(4096, 'x');
    Measurements stats;
    ScopedTextMeasurer measured(measure_cells, &stats);
    auto block = layout_text_block(&style, text, 0, 0, 64, 80, Color{});
    check_equal(block.lines.size(), size_t{64});
    check_less(stats.calls, size_t{1024});
    check_less(stats.bytes, text.size() * 20);
    for (const auto& row : block.lines) check_equal(row.text, std::string(64, 'x'));
  }

  it("keeps long combining sequences intact at a narrow width") {
    ComputedStyle style;
    style.word_break = WordBreak::BreakAll;
    std::string cluster = "x";
    for (int i = 0; i < 40; ++i) cluster += "\xCC\x81";
    const auto block = layout_text_block(&style, cluster + "b", 0, 0, 1, 80, Color{});
    check_equal(block.lines.size(), size_t{2});
    check_equal(block.lines.front().text, cluster);
    check_equal(block.lines.back().text, "b");
  }

  it("respects ordinary words, overflowing tokens, trailing spaces and invalid UTF-8") {
    ComputedStyle style;
    style.font_size = 1;
    Measurements stats;
    ScopedTextMeasurer measured(measure_cells, &stats);
    const std::string word(150, 'w');
    const auto block = layout_text_block(&style, word + " abc def", 0, 0, 5, 80, Color{});
    check_equal(block.lines.size(), size_t{3});
    check_equal(block.lines.front().text, word);
    check_equal(block.lines.back().text, "def");
    style.white_space = WhiteSpace::BreakSpaces;
    const auto spaces = layout_text_block(&style, "ab    cd", 0, 0, 4, 80, Color{});
    check_equal(spaces.lines.front().text, "ab  ");
    const auto narrow = layout_text_block(&style, "abc  ", 0, 0, 1, 80, Color{});
    check_equal(narrow.lines.size(), size_t{2});
    check_equal(narrow.lines.front().text, "abc ");
    check_equal(narrow.lines.back().text, " ");
    const std::string invalid = std::string("valid") + "\xed\xa0\x80";
    check_throws_as(approximate_text_width(&style, invalid), std::invalid_argument);
  }

  it("reuses rows within a frame and respects width, font and invalidation") {
    ComputedStyle style;
    style.font_size = 1;
    style.overflow_wrap = OverflowWrap::Anywhere;
    Measurements stats;
    ScopedTextMeasurer measured(measure_cells, &stats);
    const std::string text(128, 'z');
    {
      detail::FrameTextCache cache;
      check_equal(detail::text_line_count(&style, text, 32), size_t{4});
      const auto calls = stats.calls;
      check_equal(detail::text_line_count(&style, text, 32), size_t{4});
      check_equal(stats.calls, calls);
      check_equal(detail::text_line_count(&style, text, 64), size_t{2});
      style.font_size = 2;
      check_equal(detail::text_line_count(&style, text, 32), size_t{8});
      detail::FrameTextCache::invalidate(&stats);
      check(cache.rows.empty());
      for (int i = 0; i < 300; ++i)
        detail::text_line_count(&style, text + std::to_string(i), 32);
      check(cache.rows.size() <= 256 && cache.bytes <= 256 * 1024);
    }
    const auto calls = stats.calls;
    check_equal(detail::text_line_count(&style, text, 32), size_t{8});
    check(stats.calls > calls);
  }

  it("keeps an overscan window stable and bounds jumps to the document") {
    const std::string emoji = u8"👩‍💻";
    check_equal(MarkdownViewport::prose_chunk_size(emoji + "abc", 4), emoji.size());
    check_equal(MarkdownViewport::prose_chunk_size("one two three", 9), size_t{8});
    MarkdownViewport view;
    auto top = [](size_t i) { return static_cast<float>(i * 24); };
    check(view.select_range(0, 480, 2000, top));
    check_equal(view.first, size_t{0});
    check(view.end < 50);
    check(!view.select_range(30, 480, 2000, top));
    check(view.select_range(24000, 480, 2000, top));
    check(view.first < 1000 && view.end > 1000);
    check(view.select_range(48000, 480, 2000, top));
    check_equal(view.end, size_t{2000});
    check(view.select_range(0, 480, 0, top));
    check_equal(view.end, size_t{0});
  }
}
