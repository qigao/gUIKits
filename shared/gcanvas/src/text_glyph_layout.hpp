#pragma once

#include "gcanvas/font.hpp"

namespace gcanvas::detail
{

// Authoritative placement used by native draw commands. Preserve the
// existing codepoint lookup, top-of-line origin, bearing, newline and
// advance semantics; this is not a new shaping or font fallback engine.
// No atlas access, allocation or mutation occurs in this traversal.
template <typename Visitor>
void visit_glyph_placements(const std::map<char32_t, character>& characters,
                            float line_height, int font_size,
                            float x, float y, const std::u32string& text,
                            Visitor&& visitor)
{
    const float initial_x = x;
    const float scale = static_cast<float>(font_size) / LOADED_HEIGHT;
    character fallback_character{};
    const auto fallback = characters.find(0);
    if (fallback != characters.end())
        fallback_character = fallback->second;

    for (const char32_t token : text)
    {
        character ch = fallback_character;
        if (token > 0)
        {
            const auto glyph = characters.find(token);
            ch = glyph == characters.end() ? character{} : glyph->second;
        }

        if (token == '\n')
        {
            y += line_height * scale;
            x = initial_x;
            continue;
        }

        const float xpos = x + ch.bearing.x() * scale;
        const float ypos = y + (LOADED_HEIGHT - ch.bearing.y()) * scale;
        const float width = ch.size.x() * scale;
        const float height = ch.size.y() * scale;
        // Preserve the draw path's treatment of empty glyphs and advances.
        if (!(width <= 0.0f || height <= 0.0f))
            visitor(ch, xpos, ypos, width, height);
        x += ch.advance * scale;
    }
}

} // namespace gcanvas::detail
