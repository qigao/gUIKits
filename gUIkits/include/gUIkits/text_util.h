/*
 * gUIkits - Text Utilities
 *
 * Provides strict UTF-8 utilities and grapheme-aware rendering segmentation.
 * Unicode facts and boundaries come from Salts::Unicode; gUIkits owns font policy.
 */

#ifndef GUIKITS_TEXT_UTIL_H
#define GUIKITS_TEXT_UTIL_H

#include <gUIkits/export.h>

#include <cstddef>
#include <string>
#include <vector>
#include <cstdint>

namespace gUIkits {

// ============================================================================
// Text Segment - A run of text with the same font requirement
// ============================================================================

enum class TextSegmentType {
    Regular,  // Normal text (use primary font)
    Emoji,    // Emoji (use emoji font)
    Symbol    // Symbols that may need special font
};

struct TextSegment {
    std::string text;
    TextSegmentType type;
    float width;  // Calculated width (set during rendering)
};

// ============================================================================
// Unicode Utilities
// ============================================================================

/**
 * One strictly decoded Unicode scalar and its original UTF-8 byte range.
 */
struct Utf8Scalar {
    uint32_t value = 0;
    size_t byte_offset = 0;
    size_t byte_length = 0;
};

/**
 * Decode exactly one Unicode scalar with Salts::Unicode.
 *
 * The caller must provide a cursor in [0, text.size()). Success advances the
 * cursor and returns the scalar plus its original byte range. Malformed UTF-8,
 * including a cursor on a continuation byte, throws std::invalid_argument.
 * A cursor at or beyond text.size() throws std::out_of_range. The caller cursor
 * is unchanged on every failure. Embedded NUL is an ordinary scalar; no
 * normalization is performed. One call validates only the scalar at cursor.
 */
GUIKITS_API Utf8Scalar utf8_next_scalar(const std::string& text, size_t& cursor);

/**
 * Count Unicode scalars after strictly validating the complete UTF-8 string.
 * This is not a grapheme count or a text measurement API.
 */
GUIKITS_API size_t utf8_scalar_count(const std::string& text);

/**
 * Query the Unicode 17 Emoji property for one scalar.
 */
GUIKITS_API bool is_emoji(uint32_t codepoint);

/**
 * Query whether a scalar is an Emoji_Modifier or Emoji_Component.
 */
GUIKITS_API bool is_emoji_modifier(uint32_t codepoint);

// ============================================================================
// Text Segmentation
// ============================================================================

/**
 * Segment text into grapheme-preserving runs of regular and emoji presentation.
 *
 * Example:
 *   "Hello 👋 World 🌍" -> [
 *     {text: "Hello ", type: Regular},
 *     {text: "👋", type: Emoji},
 *     {text: " World ", type: Regular},
 *     {text: "🌍", type: Emoji}
 *   ]
 */
GUIKITS_API std::vector<TextSegment> segment_text(const std::string& text);

/**
 * Check if text contains any emoji, validating the complete UTF-8 input first.
 * Malformed input throws std::invalid_argument even after an earlier match.
 * Embedded NUL does not end the input. No normalization is performed.
 */
GUIKITS_API bool has_emoji(const std::string& text);

// ============================================================================
// Font Names
// ============================================================================

/**
 * Get the recommended emoji font name for the current platform
 */
GUIKITS_API const char* get_emoji_font_name();

/**
 * Get the recommended symbol font name for the current platform
 */
GUIKITS_API const char* get_symbol_font_name();

} // namespace gUIkits

#endif // GUIKITS_TEXT_UTIL_H
