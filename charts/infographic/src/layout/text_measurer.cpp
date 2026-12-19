#include <infographic/layout/text_measurer.h>
#include "gcanvas/context.hpp"

#include <algorithm>
#include <cmath>

namespace flex::modules::infographic {

namespace {

uint32_t decode_utf8(std::string_view s, std::size_t& i) noexcept {
    const auto b0 = static_cast<unsigned char>(s[i]);
    if (b0 < 0x80U) { ++i; return b0; }
    if ((b0 & 0xE0U) == 0xC0U && i + 1 < s.size()) {
        uint32_t cp = ((b0 & 0x1FU) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3FU);
        i += 2; return cp;
    }
    if ((b0 & 0xF0U) == 0xE0U && i + 2 < s.size()) {
        uint32_t cp = ((b0 & 0x0FU) << 12) |
                      ((static_cast<unsigned char>(s[i + 1]) & 0x3FU) << 6) |
                      (static_cast<unsigned char>(s[i + 2]) & 0x3FU);
        i += 3; return cp;
    }
    if ((b0 & 0xF8U) == 0xF0U && i + 3 < s.size()) {
        uint32_t cp = ((b0 & 0x07U) << 18) |
                      ((static_cast<unsigned char>(s[i + 1]) & 0x3FU) << 12) |
                      ((static_cast<unsigned char>(s[i + 2]) & 0x3FU) << 6) |
                      (static_cast<unsigned char>(s[i + 3]) & 0x3FU);
        i += 4; return cp;
    }
    ++i;
    return 0xFFFDU;
}

bool is_cjk_ideograph(uint32_t cp) noexcept {
    return (cp >= 0x2E80U && cp <= 0x9FFFU) ||
           (cp >= 0xAC00U && cp <= 0xD7AFU) ||
           (cp >= 0xF900U && cp <= 0xFAFFU) ||
           (cp >= 0xFE30U && cp <= 0xFE4FU) ||
           (cp >= 0xFF00U && cp <= 0xFFEFU) ||
           (cp >= 0x20000U && cp <= 0x2FA1FU);
}

bool is_no_line_start_punct(uint32_t cp) noexcept {
    switch (cp) {
        case U',': case U'.': case U'!': case U'?': case U':': case U';': case U')': case U']':
        case U'，': case U'。': case U'！': case U'？': case U'：': case U'；':
        case U'、': case U'）': case U'】': case U'》': case U'”': case U'’':
            return true;
        default:
            return false;
    }
}

std::vector<std::string_view> tokenize_breakable_units(std::string_view line) {
    std::vector<std::string_view> units;
    std::size_t i = 0;
    while (i < line.size()) {
        const std::size_t start = i;
        const uint32_t cp = decode_utf8(line, i);
        if (cp == U' ' || cp == U'\t') {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            units.push_back(line.substr(start, i - start));
            continue;
        }
        if (!is_cjk_ideograph(cp)) {
            while (i < line.size()) {
                std::size_t probe = i;
                const uint32_t next_cp = decode_utf8(line, probe);
                if (next_cp == U' ' || next_cp == U'\t' || is_cjk_ideograph(next_cp)) break;
                i = probe;
                if (next_cp == U'-' || next_cp == U'/') break;
            }
        }
        while (i < line.size()) {
            std::size_t probe = i;
            if (!is_no_line_start_punct(decode_utf8(line, probe))) break;
            i = probe;
        }
        units.push_back(line.substr(start, i - start));
    }
    return units;
}

} // namespace

WrappedTextBlock TextMeasurer::layout_paragraph(std::string_view utf8_text,
                                                const TextStyle& style,
                                                float max_wrap_width) const
{
    WrappedTextBlock out{};
    out.line_height = std::round(style.font_size * style.line_height_scale);
    if (utf8_text.empty()) return out;

    const float limit = std::max(max_wrap_width, style.font_size);
    std::size_t para_pos = 0;

    while (para_pos <= utf8_text.size()) {
        const std::size_t nl = utf8_text.find('\n', para_pos);
        std::string_view hard_line = (nl == std::string_view::npos)
            ? utf8_text.substr(para_pos)
            : utf8_text.substr(para_pos, nl - para_pos);
        if (!hard_line.empty() && hard_line.back() == '\r') {
            hard_line.remove_suffix(1);
        }

        if (hard_line.empty()) {
            out.lines.emplace_back("");
        } else {
            const auto units = tokenize_breakable_units(hard_line);
            std::string current;
            float current_w = 0.0f;

            for (std::string_view u : units) {
                const bool is_space = !u.empty() && (u[0] == ' ' || u[0] == '\t');
                if (current.empty() && is_space) continue;

                std::string candidate = current;
                candidate.append(u);
                const float cand_w = measure_span_width(candidate, style);

                if (!current.empty() && cand_w > limit) {
                    out.lines.push_back(std::move(current));
                    out.max_line_width = std::max(out.max_line_width, current_w);
                    current.clear();
                    current_w = 0.0f;
                    if (!is_space) {
                        current.assign(u);
                        current_w = measure_span_width(current, style);
                    }
                } else {
                    current = std::move(candidate);
                    current_w = cand_w;
                }
            }
            if (!current.empty()) {
                out.max_line_width = std::max(out.max_line_width, current_w);
                out.lines.push_back(std::move(current));
            }
        }

        if (nl == std::string_view::npos) break;
        para_pos = nl + 1;
    }

    out.total_height = static_cast<float>(out.lines.size()) * out.line_height;
    return out;
}

float GCanvasTextMeasurer::measure_span_width(std::string_view utf8_span,
                                              const TextStyle& style) const
{
    if (utf8_span.empty()) return 0.0f;
    const int px_size = std::max(1, static_cast<int>(std::lround(style.font_size)));
    gcanvas::Font& font = style.bold ? bold_font_ : regular_font_;
    return ctx_.measure_text(std::string(utf8_span), font, px_size).get_x();
}

float HeuristicTextMeasurer::measure_span_width(std::string_view utf8_span,
                                                const TextStyle& style) const
{
    float em_units = 0.0f;
    std::size_t i = 0;
    while (i < utf8_span.size()) {
        const uint32_t cp = decode_utf8(utf8_span, i);
        if (cp == U' ')                        em_units += 0.30f;
        else if (is_cjk_ideograph(cp))         em_units += 1.00f;
        else if (cp >= U'A' && cp <= U'Z')     em_units += 0.68f;
        else if (cp >= U'0' && cp <= U'9')     em_units += 0.58f;
        else                                   em_units += 0.54f;
    }
    const float weight_scale = style.bold ? 1.06f : 1.0f;
    return em_units * style.font_size * weight_scale;
}

} // namespace flex::modules::infographic
