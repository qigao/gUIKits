#pragma once

#include <unicode.h>
#include <algorithm>
#include <string_view>

namespace gUIkits::graphics::unicode_text {

// Salts validates the whole supplied span on each call. At a known
// grapheme boundary only the next cluster and its lookahead are needed.
// Grow the span for long combining/ZWJ sequences, never split a scalar.
inline unicode_status next_cluster(std::string_view text, size_t* cursor, vstr* cluster) {
  text.remove_prefix(*cursor);
  if (text.empty()) return SALTS_UNICODE_END;
  if (static_cast<unsigned char>(text[0]) < 128 && text[0] != '\r' &&
      (text.size() == 1 || static_cast<unsigned char>(text[1]) < 128)) {
    *cluster = vstr_from_buf(text.data(), 1);
    ++*cursor;
    return SALTS_UNICODE_OK;
  }
  size_t extent = std::min<size_t>(32, text.size());
  for (;;) {
    size_t n = extent;
    while (n && n < text.size() && (static_cast<unsigned char>(text[n]) & 0xc0) == 0x80) --n;
    if (!n) return SALTS_UNICODE_ERR_INVALID_UTF8;
    size_t consumed = 0;
    const auto status = unicode_grapheme_next(vstr_from_buf(text.data(), n), &consumed, cluster);
    if (status != SALTS_UNICODE_OK) return status;
    if (consumed < n || n == text.size()) {
      *cursor += consumed;
      return status;
    }
    extent += std::min(extent, text.size() - extent);
  }
}

} // namespace gUIkits::graphics::unicode_text
