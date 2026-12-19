#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gcanvas {
class Context;
class Font;
} // namespace gcanvas

namespace flex::modules::infographic {

struct TextStyle {
    float font_size = 14.0f;
    float line_height_scale = 1.4f;
    bool bold = false;
};

struct WrappedTextBlock {
    std::vector<std::string> lines;
    float max_line_width = 0.0f;
    float line_height = 0.0f;
    float total_height = 0.0f;
};

class TextMeasurer {
public:
    virtual ~TextMeasurer() = default;

    virtual float measure_span_width(std::string_view utf8_span,
                                     const TextStyle& style) const = 0;

    WrappedTextBlock layout_paragraph(std::string_view utf8_text,
                                      const TextStyle& style,
                                      float max_wrap_width) const;
};

class GCanvasTextMeasurer final : public TextMeasurer {
public:
    GCanvasTextMeasurer(gcanvas::Context& ctx, gcanvas::Font& regular_font,
                        gcanvas::Font* bold_font = nullptr) noexcept
        : ctx_(ctx), regular_font_(regular_font),
          bold_font_(bold_font ? *bold_font : regular_font) {}

    float measure_span_width(std::string_view utf8_span,
                             const TextStyle& style) const override;

private:
    gcanvas::Context& ctx_;
    gcanvas::Font& regular_font_;
    gcanvas::Font& bold_font_;
};

class HeuristicTextMeasurer final : public TextMeasurer {
public:
    float measure_span_width(std::string_view utf8_span,
                             const TextStyle& style) const override;
};

} // namespace flex::modules::infographic
