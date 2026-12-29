#pragma once

#include <gUIkits/core/box.h>
#include <gUIkits/text_layout.h>
#include <gUIkits/text_util.h>
#include <graphics/detail/grapheme.h>
#include <cmath>
#include <stdexcept>

namespace gUIkits::editable {

struct Metrics : EditableTextMetrics {
  const Box* box = nullptr;
};

// The cursor and selections are byte offsets. Advance one visible character
// and return its first scalar for whitespace and spacing decisions.
inline uint32_t advance(std::string_view text, size_t& cursor) {
  vstr cluster{};
  size_t offset = 0;
  unicode_scalar first{};
  if (graphics::unicode_text::next_cluster(text,&cursor,&cluster) != SALTS_UNICODE_OK ||
      unicode_utf8_next(cluster,&offset,&first) != SALTS_UNICODE_OK)
    throw std::invalid_argument("Invalid UTF-8 in editable text");
  return first.value;
}

inline size_t count(std::string_view text) {
  size_t cursor = 0, result = 0;
  while (cursor < text.size()) {
    advance(text,cursor);
    ++result;
  }
  return result;
}

inline float emoji_width(const std::string& run, const Metrics& metrics, bool bold) {
  graphics::TextMetrics measured{};
  if (metrics.box && metrics.box->measure_text(run,get_emoji_font_name(),metrics.font_size,bold,measured) &&
      std::isfinite(measured.width) && measured.width > 0) return measured.width;
  return static_cast<float>(count(run)) * metrics.font_size;
}

} // namespace gUIkits::editable
