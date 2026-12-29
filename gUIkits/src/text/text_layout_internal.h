#pragma once

#include <gUIkits/text_layout.h>
#include <unordered_map>
#include <string_view>

namespace gUIkits::detail {

// Owned by one Box update on its UI thread. Nested updates restore the
// previous scope. Keys and results own their bytes, never Element pointers.
struct GUIKITS_API FrameTextCache {
  FrameTextCache();
  ~FrameTextCache();
  FrameTextCache(const FrameTextCache&) = delete;
  FrameTextCache& operator=(const FrameTextCache&) = delete;
  static void invalidate(const void* owner);

  FrameTextCache* previous;
  TextMeasureFn measure;
  void* user;
  size_t bytes = 0;
  std::unordered_map<std::string, std::vector<std::string>> rows;
};

size_t grapheme_prefix(std::string_view text, size_t minimum);
GUIKITS_API size_t text_line_count(const ComputedStyle* style, const std::string& text, float width);

} // namespace gUIkits::detail
