#include "text_layout_internal.h"
#include <gUIkits/render_command.h>
#include <gUIkits/text_util.h>
#include <unicode.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace gUIkits {

namespace {

thread_local TextMeasureFn g_active_text_measure_fn = nullptr;
thread_local void* g_active_text_measure_user = nullptr;
thread_local detail::FrameTextCache* g_frame_cache = nullptr;

bool try_measure_real_width(const ComputedStyle* style, const std::string& text,
                            float& out_width) {
  if (!g_active_text_measure_fn || !style || text.empty()) {
    return false;
  }
  const float font_size = style->font_size > 0.0f ? style->font_size : 14.0f;
  const bool bold = style->font_weight >= FontWeight::Bold;
  const std::string family =
      style->font_family.empty() ? "sans-serif" : style->font_family;
  return g_active_text_measure_fn(g_active_text_measure_user, text, family,
                                  font_size, bold, out_width);
}

std::string trim_copy(const std::string& value) {
  size_t start = 0;
  while (start < value.size() &&
         std::isspace(static_cast<unsigned char>(value[start]))) {
    ++start;
  }
  size_t end = value.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(value[end - 1]))) {
    --end;
  }
  return value.substr(start, end - start);
}

std::string to_lower_copy(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) {
                   return static_cast<char>(std::tolower(ch));
                 });
  return value;
}

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::stringstream stream(text);
  std::string line;
  while (std::getline(stream, line)) {
    lines.push_back(line);
  }
  if (lines.empty()) {
    lines.push_back("");
  }
  return lines;
}

bool is_capitalize_boundary(char ch) {
  return std::isspace(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_' ||
         ch == '/' || ch == '.';
}

bool has_tabular_nums(const ComputedStyle* style) {
  if (!style) {
    return false;
  }
  return style->get_variable(Symbol("--font-variant-numeric"), "")
             .find("tabular-nums") != std::string::npos;
}

float base_text_width_multiplier(const ComputedStyle* style) {
  float multiplier = 0.68f;
  if (style && style->font_weight >= FontWeight::Bold) {
    multiplier = 0.85f;
  }
  if (style &&
      (style->font_family.find("Consolas") != std::string::npos ||
       style->font_family.find("Courier") != std::string::npos)) {
    multiplier = 0.65f;
  }
  return multiplier;
}

float approximate_ascii_advance(const ComputedStyle* style, char ch,
                                float font_size, float base_multiplier) {
  const unsigned char uc = static_cast<unsigned char>(ch);
  if (ch == '\t') {
    const float tab_size = style ? std::max(style->tab_size, 0.0f) : 8.0f;
    return font_size * 0.35f * tab_size;
  }
  if (std::isspace(uc)) {
    return font_size * 0.35f;
  }
  if (std::isdigit(uc)) {
    if (has_tabular_nums(style)) {
      return font_size * std::max(base_multiplier, 0.65f);
    }
    if (ch == '1') {
      return font_size * 0.42f;
    }
    if (ch == '0' || ch == '8') {
      return font_size * 0.68f;
    }
    return font_size * 0.6f;
  }
  if (std::ispunct(uc)) {
    if (ch == '.' || ch == ',' || ch == ':' || ch == ';') {
      return font_size * 0.28f;
    }
    if (ch == '-' || ch == '/' || ch == '\\') {
      return font_size * 0.36f;
    }
  }
  return font_size * base_multiplier;
}

bool grapheme_has_hard_line_break(vstr cluster) {
  size_t cursor = 0u;
  unicode_scalar scalar{};
  while (cursor < cluster.len) {
    const unicode_status status =
        unicode_utf8_next(cluster, &cursor, &scalar);
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error("Salts::Unicode failed to scan a grapheme");
    }
    if (scalar.value == '\n' || scalar.value == '\r') {
      return true;
    }
  }
  return false;
}

bool grapheme_is_unicode_whitespace(vstr cluster) {
  size_t cursor = 0u;
  unicode_scalar scalar{};
  bool saw_scalar = false;
  while (cursor < cluster.len) {
    const unicode_status status =
        unicode_utf8_next(cluster, &cursor, &scalar);
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error("Salts::Unicode failed to scan a grapheme");
    }
    saw_scalar = true;
    if ((scalar.properties & SALTS_UNICODE_PROPERTY_WHITE_SPACE) == 0u) {
      return false;
    }
  }
  return saw_scalar;
}

// Salts validates the whole supplied span on each call. At a known
// grapheme boundary only the next cluster and its lookahead are needed.
// Grow the span for long combining/ZWJ sequences, never split a scalar.
unicode_status next_cluster(std::string_view text, size_t* cursor, vstr* cluster) {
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

size_t count_letter_spacing_gaps(const std::string& text) {
  size_t gaps = 0u;
  size_t run_length = 0u;
  size_t cursor = 0u;
  vstr cluster{};

  while (cursor < text.size()) {
    const unicode_status status =
        next_cluster(text, &cursor, &cluster);
    if (status == SALTS_UNICODE_ERR_INVALID_UTF8) {
      throw std::invalid_argument("gUIkits text contains invalid UTF-8");
    }
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error(
          "Salts::Unicode failed to enumerate letter-spacing graphemes");
    }

    if (grapheme_has_hard_line_break(cluster)) {
      if (run_length > 1u) {
        gaps += run_length - 1u;
      }
      run_length = 0u;
    } else {
      ++run_length;
    }
  }

  if (run_length > 1u) {
    gaps += run_length - 1u;
  }
  return gaps;
}

size_t count_word_spacing_gaps(const std::string& text) {
  size_t gaps = 0u;
  size_t cursor = 0u;
  vstr cluster{};

  while (cursor < text.size()) {
    const unicode_status status =
        next_cluster(text, &cursor, &cluster);
    if (status == SALTS_UNICODE_ERR_INVALID_UTF8) {
      throw std::invalid_argument("gUIkits text contains invalid UTF-8");
    }
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error(
          "Salts::Unicode failed to enumerate word-spacing graphemes");
    }

    if (!grapheme_has_hard_line_break(cluster) &&
        grapheme_is_unicode_whitespace(cluster)) {
      ++gaps;
    }
  }
  return gaps;
}

float resolve_word_spacing(const ComputedStyle* style) {
  return style ? std::max(style->word_spacing, 0.0f) : 0.0f;
}

std::string collapse_whitespace_runs(const std::string& text) {
  std::string collapsed;
  collapsed.reserve(text.size());
  bool previous_was_space = false;
  for (char ch : text) {
    if (std::isspace(static_cast<unsigned char>(ch))) {
      if (!previous_was_space) {
        collapsed.push_back(' ');
        previous_was_space = true;
      }
      continue;
    }
    collapsed.push_back(ch);
    previous_was_space = false;
  }
  return trim_copy(collapsed);
}

std::vector<size_t> unicode_grapheme_boundaries(const std::string& text) {
  std::vector<size_t> boundaries;
  size_t cursor = 0u;
  vstr cluster{};

  while (cursor < text.size()) {
    const unicode_status status =
        next_cluster(text, &cursor, &cluster);
    if (status == SALTS_UNICODE_ERR_INVALID_UTF8) {
      throw std::invalid_argument("gUIkits text contains invalid UTF-8");
    }
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error(
          "Salts::Unicode failed to segment grapheme clusters");
    }
    boundaries.push_back(cursor);
  }
  return boundaries;
}

// Search by grapheme, measuring complete shaped prefixes rather than
// summing independently measured glyphs. Bracket the fit locally so a
// narrow column never measures half the remaining document per row.
size_t fitting_end(const ComputedStyle* style, const std::string& text,
                   const std::vector<size_t>& ends, size_t start,
                   float width, float suffix = 0.0f) {
  const size_t begin = start ? ends[start - 1] : 0;
  size_t lo = start, hi = ends.size() + 1;
  while (lo + 1 < hi) {
    const auto probe = hi > ends.size()
        ? start + std::min(ends.size() - start, std::max<size_t>(16, 2 * (lo - start)))
        : lo + (hi - lo) / 2;
    const auto candidate = text.substr(begin, ends[probe - 1] - begin);
    if (approximate_text_width(style, candidate) + suffix <= width) lo = probe;
    else hi = probe;
  }
  return lo;
}

// Query Unicode line breaking only through this row and its lookahead.
// A temporary span end is never a legal break. For an unbreakable word
// that may overflow, extend until its first real break or end of input.
size_t legal_end(const std::string& text, const std::vector<size_t>& ends,
                 size_t start, size_t fit, bool break_spaces, bool break_word) {
  const size_t begin = start ? ends[start - 1] : 0;
  size_t best = start;
  if (break_spaces) {
    for (size_t i = start; i < fit; ++i)
      if (text[ends[i] - 1] == ' ') best = i + 1;
  }
  // break-spaces also contributes opportunities *after* an overflowing
  // token, before the Unicode opportunity at the end of a run of spaces.
  const auto overflow_end = [&](size_t until) {
    if (break_spaces) {
      for (size_t i = fit; i < until; ++i)
        if (text[ends[i] - 1] == ' ') return i + 1;
    }
    return until;
  };
  size_t limit = fit + std::min<size_t>(8, ends.size() - fit);
  size_t cursor = 0;
  for (;;) {
    const size_t size = ends[limit - 1] - begin;
    const auto input = vstr_from_buf(text.data() + begin, size);
    size_t offset = 0;
    unicode_line_break_opportunity opportunity{};
    while (cursor < size) {
      const size_t before = cursor;
      const auto status = unicode_line_break_next(input, &cursor, &offset, &opportunity);
      if (status == SALTS_UNICODE_END || (status == SALTS_UNICODE_OK && offset == size)) {
        cursor = before;
        break;
      }
      if (status != SALTS_UNICODE_OK || cursor != offset || cursor <= before || cursor > size)
        throw std::runtime_error("Salts::Unicode failed to enumerate line breaks");
      const auto it = std::lower_bound(ends.begin() + start, ends.begin() + limit, begin + offset);
      if (*it != begin + offset) continue;
      const auto next = static_cast<size_t>(it - ends.begin()) + 1;
      if (next > fit) {
        if (best != start) return best;
        return break_word ? fit : overflow_end(next);
      }
      best = std::max(best, next);
    }
    if (best != start) return best;
    if (break_word) return fit;
    if (limit == ends.size()) return overflow_end(limit);
    limit += std::min(limit - start, ends.size() - limit);
  }
}

std::vector<std::string> wrap_uncached(const ComputedStyle* style,
                                            const std::string& line,
                                            float max_width,
                                            bool preserve_spaces,
                                            bool break_spaces,
                                            bool break_word,
                                            bool break_all) {
  if (!style) return {};
  if (max_width <= 0.0f || line.empty() ||
      (line.size() <= 160 && approximate_text_width(style, line) <= max_width))
    return {line};

  const auto ends = unicode_grapheme_boundaries(line);
  std::vector<std::string> wrapped;
  size_t start = 0;
  while (start < ends.size()) {
    const size_t begin = start ? ends[start - 1] : 0;
    const size_t fit = fitting_end(style, line, ends, start, max_width);
    size_t end = fit;
    if (!break_all && fit < ends.size())
      end = legal_end(line, ends, start, fit, break_spaces, break_word);
    // Progress even when one grapheme is wider than the column.
    end = std::max(start + 1, end);
    auto segment = line.substr(begin, ends[end - 1] - begin);
    start = end;
    if (!preserve_spaces) {
      segment = trim_copy(segment);
      while (start < ends.size() && ends[start] == ends[start - 1] + 1 &&
             std::isspace(static_cast<unsigned char>(line[ends[start - 1]]))) ++start;
    }
    if (!segment.empty()) wrapped.push_back(std::move(segment));
  }
  if (wrapped.empty()) wrapped.emplace_back();
  return wrapped;
}

std::vector<std::string> wrap_line_to_width(const ComputedStyle* style,
                                            const std::string& line,
                                            float width, bool preserve_spaces,
                                            bool break_spaces, bool break_word,
                                            bool break_all) {
  const auto wrap = [&] {
    return wrap_uncached(style, line, width, preserve_spaces, break_spaces,
                         break_word, break_all);
  };
  auto* cache = g_frame_cache;
  if (!cache || cache->measure != g_active_text_measure_fn ||
      cache->user != g_active_text_measure_user || !style ||
      line.size() < 32 || line.size() > 8192 || style->font_family.size() > 256)
    return wrap();

  // Only inputs to width measurement and wrapping belong in the key.
  // Alignment, color and decoration are resolved after wrapping.
  std::string key;
  key.reserve(40 + style->font_family.size() + line.size());
  const auto append = [&](const auto& value) {
    key.append(reinterpret_cast<const char*>(&value), sizeof(value));
  };
  append(width);
  append(style->font_size);
  append(style->font_weight);
  append(style->text_transform);
  append(style->letter_spacing);
  append(style->word_spacing);
  append(style->tab_size);
  append(has_tabular_nums(style));
  append(preserve_spaces);
  append(break_spaces);
  append(break_word);
  append(break_all);
  append(style->font_family.size());
  key += style->font_family;
  key += line;
  if (const auto it = cache->rows.find(key); it != cache->rows.end()) return it->second;
  auto result = wrap();
  constexpr size_t max_bytes = 256 * 1024;
  const auto bytes = key.size() + line.size() + result.size() * sizeof(std::string);
  if (cache->rows.size() < 256 && bytes <= max_bytes - cache->bytes) {
    if (cache->rows.emplace(std::move(key), result).second) cache->bytes += bytes;
  }
  return result;
}

std::string truncate_grapheme_prefix_to_width(const ComputedStyle* style,
                                              const std::string& text,
                                              float max_width,
                                              float suffix_width) {
  const auto ends = unicode_grapheme_boundaries(text);
  const auto fit = fitting_end(style, text, ends, 0, max_width, suffix_width);
  return text.substr(0, fit ? ends[fit - 1] : 0);
}

std::string truncate_text_with_ellipsis(const ComputedStyle* style,
                                        const std::string& text,
                                        float max_width) {
  if (!style || max_width <= 0.0f) {
    return "";
  }

  if (approximate_text_width(style, text) <= max_width) {
    return text;
  }

  static const std::string ellipsis = "...";
  const float ellipsis_width = approximate_text_width(style, ellipsis);
  if (ellipsis_width > max_width) {
    return "";
  }

  return truncate_grapheme_prefix_to_width(style, text, max_width, ellipsis_width) +
         ellipsis;
}

std::string truncate_text_to_width(const ComputedStyle* style,
                                   const std::string& text,
                                   float max_width) {
  if (!style || max_width <= 0.0f) {
    return "";
  }

  if (approximate_text_width(style, text) <= max_width) {
    return text;
  }

  return truncate_grapheme_prefix_to_width(style, text, max_width, 0.0f);
}

int parse_line_clamp(const ComputedStyle* style) {
  if (!style) {
    return 0;
  }

  std::string raw = trim_copy(style->get_variable(Symbol("--max-lines"), ""));
  if (raw.empty()) {
    raw = trim_copy(style->get_variable(Symbol("--line-clamp"), ""));
  }
  if (raw.empty()) {
    return 0;
  }

  const int value = std::atoi(raw.c_str());
  return value > 0 ? value : 0;
}

float resolve_text_decoration_thickness(const ComputedStyle* style,
                                        float font_size) {
  if (!style) {
    return 1.0f;
  }

  const std::string raw = trim_copy(
      style->get_variable(Symbol("--text-decoration-thickness"), ""));
  if (raw.empty() || raw == "auto" || raw == "from-font") {
    return std::max(font_size * 0.06f, 1.0f);
  }
  if (!raw.empty() && raw.back() == '%') {
    return std::max(
        font_size * std::strtof(raw.substr(0, raw.size() - 1).c_str(), nullptr) /
            100.0f,
        1.0f);
  }

  const float value = std::strtof(raw.c_str(), nullptr);
  return value > 0.0f ? value : std::max(font_size * 0.06f, 1.0f);
}

float resolve_text_underline_offset(const ComputedStyle* style, float font_size) {
  if (!style) {
    return 0.0f;
  }

  const std::string raw =
      trim_copy(style->get_variable(Symbol("--text-underline-offset"), ""));
  if (raw.empty() || raw == "auto") {
    return font_size * 0.1f;
  }
  if (!raw.empty() && raw.back() == '%') {
    return font_size * std::strtof(raw.substr(0, raw.size() - 1).c_str(), nullptr) /
           100.0f;
  }

  return std::strtof(raw.c_str(), nullptr);
}

BorderStyle resolve_text_decoration_style(const ComputedStyle* style) {
  if (!style) {
    return BorderStyle::Solid;
  }
  const std::string value =
      to_lower_copy(trim_copy(style->get_variable(
          Symbol("--text-decoration-style"), "solid")));
  if (value == "dashed") {
    return BorderStyle::Dashed;
  }
  if (value == "dotted") {
    return BorderStyle::Dotted;
  }
  if (value == "double") {
    return BorderStyle::Double;
  }
  if (value == "wavy") {
    return BorderStyle::Wavy;
  }
  if (value == "none") {
    return BorderStyle::None;
  }
  return BorderStyle::Solid;
}

float resolve_text_line_through_offset(float font_size) {
  return -font_size * 0.3f;
}

std::vector<std::string> normalize_text_lines(const ComputedStyle* style,
                                              const std::string& text,
                                              float max_width) {
  std::vector<std::string> lines;
  if (!style) {
    return lines;
  }

  const std::string transformed = transform_text_for_layout(style, text);

  const std::string white_space =
      trim_copy(style->get_variable(Symbol("--white-space"), ""));
  const std::string text_wrap =
      trim_copy(style->get_variable(Symbol("--text-wrap"), ""));
  const std::string text_wrap_mode =
      trim_copy(style->get_variable(Symbol("--text-wrap-mode"), ""));
  const std::string overflow_wrap =
      trim_copy(style->get_variable(Symbol("--overflow-wrap"), ""));
  const std::string word_break =
      trim_copy(style->get_variable(Symbol("--word-break"), ""));
  const bool preserve_spaces = white_space == "pre" ||
                               white_space == "pre-wrap" ||
                               white_space == "break-spaces";
  const bool break_spaces = white_space == "break-spaces";
  const bool no_wrap = white_space == "pre" || white_space == "nowrap" ||
                       text_wrap == "nowrap" ||
                       text_wrap_mode == "nowrap";
  const bool collapse_spaces =
      white_space.empty() || white_space == "normal" || white_space == "nowrap" ||
      white_space == "pre-line";
  const bool break_word =
      overflow_wrap == "break-word" || overflow_wrap == "anywhere" ||
      word_break == "break-word";
  const bool break_all =
      word_break == "break-all" || overflow_wrap == "anywhere";

  std::vector<std::string> base_lines;
  if (white_space == "nowrap") {
    std::string single_line = transformed;
    std::replace(single_line.begin(), single_line.end(), '\n', ' ');
    if (collapse_spaces) {
      single_line = collapse_whitespace_runs(single_line);
    }
    base_lines.push_back(single_line);
  } else {
    base_lines = split_lines(transformed);
    if (collapse_spaces) {
      for (auto& line : base_lines) {
        line = collapse_whitespace_runs(line);
      }
    }
  }

  for (const auto& base_line : base_lines) {
    if (no_wrap) {
      lines.push_back(base_line);
    } else {
      const auto wrapped = wrap_line_to_width(style, base_line, max_width,
                                              preserve_spaces, break_spaces,
                                              break_word, break_all);
      lines.insert(lines.end(), wrapped.begin(), wrapped.end());
    }
  }
  if (lines.empty()) {
    lines.push_back("");
  }

  const int line_clamp = parse_line_clamp(style);
  bool clamped = false;
  if (line_clamp > 0 && static_cast<int>(lines.size()) > line_clamp) {
    lines.resize(static_cast<size_t>(line_clamp));
    clamped = true;
  }

  const std::string text_overflow =
      trim_copy(style->get_variable(Symbol("--text-overflow"), ""));
  if (!lines.empty() && white_space == "nowrap") {
    if (text_overflow == "ellipsis") {
      lines.front() = truncate_text_with_ellipsis(style, lines.front(), max_width);
    } else if (text_overflow == "clip") {
      lines.front() = truncate_text_to_width(style, lines.front(), max_width);
    }
  }

  if (clamped && !lines.empty()) {
    lines.back() = truncate_text_with_ellipsis(style, lines.back() + "...", max_width);
    if (lines.back().empty()) {
      lines.back() = "...";
    }
  }

  return lines;
}

TextAlign parse_text_align_keyword(const std::string& raw, TextAlign fallback) {
  const std::string value = to_lower_copy(trim_copy(raw));
  if (value == "left") {
    return TextAlign::Left;
  }
  if (value == "center") {
    return TextAlign::Center;
  }
  if (value == "right") {
    return TextAlign::Right;
  }
  if (value == "justify") {
    return TextAlign::Justify;
  }
  if (value == "start") {
    return TextAlign::Start;
  }
  if (value == "end") {
    return TextAlign::End;
  }
  return fallback;
}

TextAlign resolve_text_align_last(const ComputedStyle* style,
                                  TextAlign base_align) {
  if (!style) {
    return base_align;
  }
  const std::string raw =
      style->get_variable(Symbol("--text-align-last"), "");
  const std::string value = to_lower_copy(trim_copy(raw));
  if (value.empty()) {
    return base_align;
  }
  if (value == "auto") {
    return base_align == TextAlign::Justify ? TextAlign::Start : base_align;
  }
  return parse_text_align_keyword(value, base_align);
}

} // namespace

detail::FrameTextCache::FrameTextCache()
    : previous(g_frame_cache), measure(g_active_text_measure_fn),
      user(g_active_text_measure_user) {
  g_frame_cache = this;
}

detail::FrameTextCache::~FrameTextCache() { g_frame_cache = previous; }

void detail::FrameTextCache::invalidate(const void* owner) {
  for (auto* cache = g_frame_cache; cache; cache = cache->previous) {
    if (cache->user == owner) {
      cache->rows.clear();
      cache->bytes = 0;
    }
  }
}

size_t detail::grapheme_prefix(std::string_view text, size_t minimum) {
  size_t cursor = 0;
  vstr cluster{};
  while (cursor < minimum && cursor < text.size()) {
    if (next_cluster(text, &cursor, &cluster) != SALTS_UNICODE_OK) return 0;
  }
  return cursor;
}

size_t detail::text_line_count(const ComputedStyle* style, const std::string& text, float width) {
  return normalize_text_lines(style, text, width).size();
}

Direction resolve_text_direction_for_content(const ComputedStyle* style,
                                             const std::string& text) {
  const Direction fallback = style ? style->direction : Direction::Ltr;
  if (!style || style->unicode_bidi != UnicodeBidi::Plaintext || text.empty()) {
    return fallback;
  }

  uint8_t paragraph_level = 0u;
  const unicode_status status = unicode_bidi_paragraph_level(
      vstr_from_buf(text.data(), text.size()), &paragraph_level);
  if (status == SALTS_UNICODE_ERR_INVALID_UTF8) {
    throw std::invalid_argument("gUIkits text contains invalid UTF-8");
  }
  if (status != SALTS_UNICODE_OK) {
    throw std::runtime_error("Salts::Unicode failed to resolve paragraph direction");
  }
  return paragraph_level == 0u ? Direction::Ltr : Direction::Rtl;
}

std::string transform_text_for_layout(const ComputedStyle* style,
                                      const std::string& text) {
  if (!style || text.empty()) {
    return text;
  }

  std::string transformed = text;
  switch (style->text_transform) {
  case TextTransform::Uppercase:
    std::transform(
        transformed.begin(), transformed.end(), transformed.begin(),
        [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return transformed;
  case TextTransform::Lowercase:
    std::transform(
        transformed.begin(), transformed.end(), transformed.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return transformed;
  case TextTransform::Capitalize: {
    bool capitalize_next = true;
    for (char& ch : transformed) {
      if (capitalize_next &&
          std::isalpha(static_cast<unsigned char>(ch))) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        capitalize_next = false;
        continue;
      }
      capitalize_next = is_capitalize_boundary(ch);
    }
    return transformed;
  }
  case TextTransform::None:
  default:
    return transformed;
  }
}

ScopedTextMeasurer::ScopedTextMeasurer(TextMeasureFn fn, void* user) noexcept
    : prev_fn_(g_active_text_measure_fn), prev_user_(g_active_text_measure_user) {
  g_active_text_measure_fn = fn;
  g_active_text_measure_user = user;
}

ScopedTextMeasurer::~ScopedTextMeasurer() noexcept {
  g_active_text_measure_fn = prev_fn_;
  g_active_text_measure_user = prev_user_;
}

float approximate_text_width(const ComputedStyle* style, const std::string& text) {
  if (!style) {
    return 0.0f;
  }

  const std::string transformed = transform_text_for_layout(style, text);
  if (transformed.empty()) {
    return 0.0f;
  }

  const float font_size = style->font_size > 0.0f ? style->font_size : 14.0f;
  const float spacing_width = style->letter_spacing > 0.0f
      ? static_cast<float>(count_letter_spacing_gaps(transformed)) * style->letter_spacing : 0.0f;
  const float word_spacing_width = resolve_word_spacing(style) > 0.0f
      ? static_cast<float>(count_word_spacing_gaps(transformed)) * resolve_word_spacing(style) : 0.0f;

  // Spacing used to validate text as a side effect. Preserve the error
  // contract for real measurers even when both spacing passes are skipped.
  if (g_active_text_measure_fn != nullptr && !has_tabular_nums(style)) {
    if (!vstr_utf8_valid(vstr_from_buf(transformed.data(), transformed.size())))
      throw std::invalid_argument("gUIkits text contains invalid UTF-8");
    if (transformed.find('\t') == std::string::npos &&
        transformed.find('\n') == std::string::npos &&
        transformed.find('\r') == std::string::npos) {
      float real_width = 0.0f;
      if (try_measure_real_width(style, transformed, real_width)) {
        return real_width + spacing_width + word_spacing_width;
      }
    } else {
      float measured_total = 0.0f;
      bool all_measured = true;
      size_t run_start = 0u;
      const float tab_size = std::max(style->tab_size, 0.0f);
      float space_w = 0.0f;
      const bool have_space_w = try_measure_real_width(style, " ", space_w);
      for (size_t i = 0u; i <= transformed.size(); ++i) {
        const bool is_end = (i == transformed.size());
        const char ch = is_end ? '\0' : transformed[i];
        if (is_end || ch == '\t' || ch == '\n' || ch == '\r') {
          if (i > run_start) {
            float seg_w = 0.0f;
            if (!try_measure_real_width(style, transformed.substr(run_start, i - run_start),
                                        seg_w)) {
              all_measured = false;
              break;
            }
            measured_total += seg_w;
          }
          if (!is_end && ch == '\t') {
            measured_total += (have_space_w ? space_w : font_size * 0.35f) * tab_size;
          }
          run_start = i + 1u;
        }
      }
      if (all_measured) {
        return measured_total + spacing_width + word_spacing_width;
      }
    }
  }

  const float multiplier = base_text_width_multiplier(style);
  float base_width = 0.0f;

  size_t cursor = 0u;
  vstr cluster{};
  while (cursor < transformed.size()) {
    const unicode_status status =
        next_cluster(transformed, &cursor, &cluster);
    if (status == SALTS_UNICODE_ERR_INVALID_UTF8) {
      throw std::invalid_argument("gUIkits text contains invalid UTF-8");
    }
    if (status != SALTS_UNICODE_OK) {
      throw std::runtime_error(
          "Salts::Unicode failed to enumerate approximate-width graphemes");
    }
    if (grapheme_has_hard_line_break(cluster)) {
      continue;
    }

    size_t scalar_cursor = 0u;
    unicode_scalar first{};
    const unicode_status scalar_status =
        unicode_utf8_next(cluster, &scalar_cursor, &first);
    if (scalar_status != SALTS_UNICODE_OK) {
      throw std::runtime_error(
          "Salts::Unicode failed to inspect approximate-width grapheme");
    }

    if (cluster.len == 1u && first.value <= 0x7fu) {
      base_width += approximate_ascii_advance(
          style, static_cast<char>(first.value), font_size, multiplier);
    } else if ((first.properties & SALTS_UNICODE_PROPERTY_WHITE_SPACE) != 0u) {
      base_width += font_size * 0.35f;
    } else {
      // This remains a fallback estimate, not shaping. A complete extended
      // grapheme cluster contributes one typographic unit regardless of its
      // UTF-8 byte length or number of combining/ZWJ scalars.
      base_width += font_size * multiplier;
    }
  }

  return base_width + spacing_width + word_spacing_width;
}

float approximate_segmented_text_width(const ComputedStyle* style,
                                       const std::string& text) {
  if (!style) {
    return 0.0f;
  }

  const std::string transformed = transform_text_for_layout(style, text);
  ComputedStyle measure_style = *style;
  measure_style.letter_spacing = 0.0f;
  measure_style.word_spacing = 0.0f;

  float width = 0.0f;
  size_t grapheme_count = 0u;
  for (const auto& segment : segment_text(transformed)) {
    const size_t segment_graphemes =
        unicode_grapheme_boundaries(segment.text).size();
    if (segment.type == TextSegmentType::Emoji) {
      width += static_cast<float>(segment_graphemes) * measure_style.font_size;
    } else {
      width += approximate_text_width(&measure_style, segment.text);
    }
    grapheme_count += segment_graphemes;
  }

  if (grapheme_count > 1u) {
    width += std::max(style->letter_spacing, 0.0f) *
             static_cast<float>(grapheme_count - 1u);
  }
  width += static_cast<float>(count_word_spacing_gaps(transformed)) *
           resolve_word_spacing(style);
  return width;
}

float emit_segmented_text_line(RenderCommandList& commands, const ComputedStyle* style,
                               const std::string& text, float x, float baseline_y,
                               const Color& color, bool bold) {
  if (!style || text.empty()) {
    return 0.0f;
  }

  const std::string transformed = transform_text_for_layout(style, text);
  ComputedStyle measure_style = *style;
  measure_style.letter_spacing = 0.0f;
  measure_style.word_spacing = 0.0f;

  const auto emit_segments = [&](float origin_x, float origin_y,
                                 const Color& draw_color) {
    float current_x = origin_x;
    const float letter_spacing = std::max(style->letter_spacing, 0.0f);
    const float word_spacing = resolve_word_spacing(style);
    bool has_previous_grapheme = false;
    for (const auto& segment : segment_text(transformed)) {
      const size_t segment_graphemes =
          unicode_grapheme_boundaries(segment.text).size();
      if (segment_graphemes == 0u) {
        continue;
      }

      if (has_previous_grapheme) {
        current_x += letter_spacing;
      }

      if (segment.type == TextSegmentType::Emoji) {
        commands.draw_text(segment.text, current_x, origin_y,
                           get_emoji_font_name(), style->font_size, bold,
                           draw_color);
        current_x += static_cast<float>(segment_graphemes) * style->font_size;
      } else {
        const std::string font_name =
            style->font_family.empty() ? "Arial" : style->font_family;
        if (g_active_text_measure_fn != nullptr && letter_spacing > 0.0f) {
          size_t cluster_cursor = 0u;
          vstr cluster{};
          size_t emitted_in_segment = 0u;
          while (cluster_cursor < segment.text.size()) {
            const size_t cluster_start = cluster_cursor;
            const unicode_status status =
                next_cluster(segment.text, &cluster_cursor, &cluster);
            if (status != SALTS_UNICODE_OK) {
              throw std::runtime_error(
                  "Salts::Unicode failed to segment emitted text");
            }
            if (emitted_in_segment > 0u) {
              current_x += letter_spacing;
            }
            const std::string glyph =
                segment.text.substr(cluster_start, cluster_cursor - cluster_start);
            if (glyph == "\t") {
              current_x += approximate_text_width(&measure_style, glyph) + word_spacing;
            } else if (grapheme_is_unicode_whitespace(cluster)) {
              current_x += approximate_text_width(&measure_style, glyph) + word_spacing;
            } else {
              commands.draw_text(glyph, current_x, origin_y, font_name,
                                 style->font_size, bold, draw_color);
              current_x += approximate_text_width(&measure_style, glyph);
            }
            ++emitted_in_segment;
          }
        } else if (word_spacing <= 0.0f && segment.text.find('\t') == std::string::npos) {
          commands.draw_text(segment.text, current_x, origin_y, font_name,
                             style->font_size, bold, draw_color);
          current_x += approximate_text_width(&measure_style, segment.text);
        } else {
          size_t cluster_cursor = 0u;
          size_t run_start = 0u;
          vstr cluster{};

          while (cluster_cursor < segment.text.size()) {
            const size_t cluster_start = cluster_cursor;
            const unicode_status status =
                next_cluster(segment.text, &cluster_cursor, &cluster);
            if (status != SALTS_UNICODE_OK) {
              throw std::runtime_error(
                  "Salts::Unicode failed to segment emitted text");
            }

            const bool whitespace = grapheme_is_unicode_whitespace(cluster);
            if (!whitespace) {
              continue;
            }

            if (cluster_start > run_start) {
              const std::string run =
                  segment.text.substr(run_start, cluster_start - run_start);
              commands.draw_text(run, current_x, origin_y, font_name,
                                 style->font_size, bold, draw_color);
              current_x += approximate_text_width(&measure_style, run);
            }

            const std::string whitespace_text =
                segment.text.substr(cluster_start, cluster_cursor - cluster_start);
            current_x += approximate_text_width(&measure_style, whitespace_text) +
                         word_spacing;
            run_start = cluster_cursor;
          }

          if (run_start < segment.text.size()) {
            const std::string run = segment.text.substr(run_start);
            commands.draw_text(run, current_x, origin_y, font_name,
                               style->font_size, bold, draw_color);
            current_x += approximate_text_width(&measure_style, run);
          }
        }
      }

      if ((g_active_text_measure_fn == nullptr || segment.type == TextSegmentType::Emoji) &&
          segment_graphemes > 1u) {
        current_x += letter_spacing *
                     static_cast<float>(segment_graphemes - 1u);
      }
      has_previous_grapheme = true;
    }
    return current_x - origin_x;
  };

  if (style->has_text_shadow) {
    for (const auto& shadow : style->text_shadows) {
      if (shadow.color.a <= 0.0f) {
        continue;
      }
      const bool use_blur = commands.capabilities().blur && shadow.blur_radius > 0.0f;
      if (use_blur) {
        commands.save();
        commands.set_blur(gUIkits::graphics::BlurFilter(shadow.blur_radius));
      }
      emit_segments(x + shadow.offset_x, baseline_y + shadow.offset_y,
                    shadow.color);
      if (use_blur) {
        commands.restore();
      }
    }
  }

  return emit_segments(x, baseline_y, color);
}

float resolve_line_height(const ComputedStyle* style) {
  if (!style) {
    return 0.0f;
  }

  const float font_size = style->font_size > 0.0f ? style->font_size : 16.0f;
  const std::string raw = trim_copy(style->get_variable(Symbol("--line-height"), ""));
  if (raw.empty() || raw == "normal") {
    return font_size * 1.6f;
  }
  if (!raw.empty() && raw.back() == '%') {
    return font_size * std::strtof(raw.substr(0, raw.size() - 1).c_str(), nullptr) /
           100.0f;
  }
  if (raw.size() >= 2 && raw.compare(raw.size() - 2, 2, "px") == 0) {
    return std::strtof(raw.substr(0, raw.size() - 2).c_str(), nullptr);
  }
  if (raw.size() >= 2 && raw.compare(raw.size() - 2, 2, "em") == 0) {
    return font_size * std::strtof(raw.substr(0, raw.size() - 2).c_str(), nullptr);
  }
  if (raw.size() >= 3 && raw.compare(raw.size() - 3, 3, "rem") == 0) {
    return 16.0f * std::strtof(raw.substr(0, raw.size() - 3).c_str(), nullptr);
  }

  const float numeric = std::strtof(raw.c_str(), nullptr);
  return numeric > 0.0f ? font_size * numeric : font_size * 1.6f;
}

float resolve_line_height_with_default_multiplier(const ComputedStyle* style,
                                                  float default_multiplier) {
  if (!style) {
    return 0.0f;
  }

  const std::string raw = trim_copy(style->get_variable(Symbol("--line-height"), ""));
  if (raw.empty() || raw == "normal") {
    const float font_size = style->font_size > 0.0f ? style->font_size : 16.0f;
    return font_size * default_multiplier;
  }
  return resolve_line_height(style);
}

float resolve_line_text_top(float line_top, const EditableTextMetrics& metrics) {
  return line_top + std::max(metrics.line_height - metrics.font_size, 0.0f) * 0.5f;
}

TextVerticalAlign resolve_text_vertical_align(const ComputedStyle* style,
                                              TextVerticalAlign fallback) {
  if (!style) {
    return fallback;
  }

  const std::string raw =
      trim_copy(style->get_variable(Symbol("--vertical-align"), ""));
  if (raw == "top") {
    return TextVerticalAlign::Top;
  }
  if (raw == "bottom") {
    return TextVerticalAlign::Bottom;
  }
  if (raw == "middle" || raw == "center") {
    return TextVerticalAlign::Middle;
  }
  return fallback;
}

EditableTextMetrics resolve_editable_text_metrics(
    const ComputedStyle* style, float font_size_fallback,
    Symbol text_color_var, const Color& default_text_color,
    Symbol placeholder_color_var, const Color& default_placeholder_color,
    float default_line_height_multiplier) {
  EditableTextMetrics metrics;
  if (!style) {
    return metrics;
  }

  metrics.font_family = style->font_family.empty() ? "Arial" : style->font_family;
  metrics.font_size = font_size_fallback > 0.0f ? font_size_fallback : style->font_size;
  if (metrics.font_size <= 0.0f) {
    metrics.font_size = 16.0f;
  }
  metrics.line_height =
      resolve_line_height_with_default_multiplier(style, default_line_height_multiplier);
  metrics.char_width =
      approximate_text_width(style, has_tabular_nums(style) ? "0" : "a");
  if (metrics.char_width <= 0.0f) {
    metrics.char_width = metrics.font_size * 0.6f;
  }
  metrics.padding_left = style->padding[3];
  metrics.padding_right = style->padding[1];
  metrics.padding_top = style->padding[0];
  metrics.direction = style->direction;
  metrics.text_color = style->get_variable_color(
      text_color_var, style->get_variable_color(Symbol("--text-color"), default_text_color));
  metrics.placeholder_color =
      style->get_variable_color(placeholder_color_var, default_placeholder_color);
  return metrics;
}

TextLayoutBlock layout_text_block(const ComputedStyle* style, const std::string& text,
                                  float x, float y, float width, float height,
                                  const Color& color,
                                  TextVerticalAlign vertical_align) {
  TextLayoutBlock block;
  if (!style || text.empty() || width <= 0.0f || height <= 0.0f) {
    return block;
  }

  block.color = color;
  block.decoration_color = style->get_variable_color(
      Symbol("--text-decoration-color"), block.color);
  if (style->has_text_shadow) {
    block.text_shadows = style->text_shadows;
  }
  block.font_family = style->font_family.empty() ? "Arial" : style->font_family;
  block.font_size = style->font_size;
  block.bold = style->font_weight >= FontWeight::Bold;
  block.tabular_nums = has_tabular_nums(style);
  block.letter_spacing = std::max(style->letter_spacing, 0.0f);
  block.word_spacing = resolve_word_spacing(style);
  block.text_indent = style->text_indent;
  block.tab_size = style->tab_size;
  block.line_height = resolve_line_height(style);
  block.decoration_thickness =
      resolve_text_decoration_thickness(style, block.font_size);
  block.decoration_style = resolve_text_decoration_style(style);
  block.underline_offset =
      resolve_text_underline_offset(style, block.font_size);
  block.line_through_offset = resolve_text_line_through_offset(block.font_size);

  const std::string text_decoration =
      trim_copy(style->get_variable(Symbol("--text-decoration"), ""));
  block.overline = text_decoration.find("overline") != std::string::npos;
  block.underline = text_decoration.find("underline") != std::string::npos;
  block.line_through =
      text_decoration.find("line-through") != std::string::npos;

  const auto lines = normalize_text_lines(style, text, width);
  if (lines.empty()) {
    return block;
  }

  const float total_height = block.line_height * static_cast<float>(lines.size());
  float top_offset = 0.0f;
  if (vertical_align == TextVerticalAlign::Middle) {
    top_offset = std::max(height - total_height, 0.0f) * 0.5f;
  } else if (vertical_align == TextVerticalAlign::Bottom) {
    top_offset = std::max(height - total_height, 0.0f);
  }

  block.lines.reserve(lines.size());
  for (size_t i = 0; i < lines.size(); ++i) {
    const float line_width = approximate_text_width(style, lines[i]);
    const bool is_last_line = i + 1 == lines.size();
    const std::string text_align_last_value =
        is_last_line
            ? to_lower_copy(trim_copy(
                  style->get_variable(Symbol("--text-align-last"), "")))
            : "";
    TextAlign align = style->text_align;
    if (is_last_line && !text_align_last_value.empty()) {
      align = resolve_text_align_last(style, style->text_align);
    }
    const Direction line_direction =
        resolve_text_direction_for_content(style, lines[i]);
    const float indent =
        i == 0 ? (line_direction == Direction::Rtl ? -block.text_indent
                                                   : block.text_indent)
               : 0.0f;
    float line_x = x + indent;
    if (align == TextAlign::Start) {
      align = line_direction == Direction::Rtl ? TextAlign::Right
                                               : TextAlign::Left;
    } else if (align == TextAlign::End) {
      align = line_direction == Direction::Rtl ? TextAlign::Left
                                               : TextAlign::Right;
    }
    if (align == TextAlign::Center) {
      line_x += std::max(width - line_width, 0.0f) * 0.5f;
    } else if (align == TextAlign::Right) {
      line_x += std::max(width - line_width, 0.0f);
    }
    float justify_spacing = 0.0f;
    float visual_line_width = line_width;
    const bool justify_line =
        align == TextAlign::Justify &&
        (!is_last_line || text_align_last_value == "justify");
    if (justify_line) {
      const size_t gaps = count_word_spacing_gaps(lines[i]);
      if (gaps > 0 && line_width < width) {
        justify_spacing = (width - line_width) / static_cast<float>(gaps);
        visual_line_width = width;
      }
    }

    const float line_y =
        y + top_offset + static_cast<float>(i) * block.line_height +
        std::max(block.line_height - block.font_size, 0.0f) * 0.5f;
    block.lines.push_back(
        {lines[i], line_x, line_y, visual_line_width, justify_spacing});
  }

  return block;
}

void emit_text_decoration_line(RenderCommandList& commands, float x1, float y,
                               float x2, const Color& color, float thickness,
                               BorderStyle style) {
  if (thickness <= 0.0f || color.a <= 0.0f || style == BorderStyle::None ||
      x2 <= x1) {
    return;
  }
  if (style == BorderStyle::Solid) {
    commands.draw_line(x1, y, x2, y, Paint::solid(color), thickness);
    return;
  }
  if (style == BorderStyle::Double) {
    const float offset = std::max(thickness * 1.5f, 1.0f);
    commands.draw_line(x1, y - offset, x2, y - offset, Paint::solid(color),
                       thickness);
    commands.draw_line(x1, y + offset, x2, y + offset, Paint::solid(color),
                       thickness);
    return;
  }
  if (style == BorderStyle::Wavy) {
    const float amplitude = std::max(thickness * 1.25f, 1.0f);
    const float step = std::max(thickness * 2.0f, 2.0f);
    float cursor = x1;
    float current_y = y;
    bool up = true;
    while (cursor < x2) {
      const float next_x = std::min(x2, cursor + step);
      const float next_y = y + (up ? -amplitude : amplitude);
      commands.draw_line(cursor, current_y, next_x, next_y,
                         Paint::solid(color), thickness);
      cursor = next_x;
      current_y = next_y;
      up = !up;
    }
    return;
  }

  const float length = x2 - x1;
  const float dash_length =
      style == BorderStyle::Dashed ? std::max(thickness * 3.0f, thickness)
                                   : std::max(thickness, 1.0f);
  const float gap_length =
      style == BorderStyle::Dashed ? std::max(thickness * 2.0f, thickness)
                                   : std::max(thickness * 1.5f, thickness);
  for (float cursor = 0.0f; cursor < length;
       cursor += dash_length + gap_length) {
    const float seg_start = cursor;
    const float seg_end = std::min(length, cursor + dash_length);
    commands.draw_line(x1 + seg_start, y, x1 + seg_end, y,
                       Paint::solid(color), thickness);
  }
}

void emit_text_block(RenderCommandList& commands, const TextLayoutBlock& block) {
  const auto emit_line_segments = [&](const TextLayoutLine& line,
                                      const Color& color, float dx,
                                      float dy) {
    float current_x = line.x + dx;
    const auto segments = segment_text(line.text);
    for (size_t i = 0; i < segments.size(); ++i) {
      const auto& segment = segments[i];
      const std::string font_name =
          segment.type == TextSegmentType::Emoji ? get_emoji_font_name()
                                                 : block.font_family;

      if (segment.type == TextSegmentType::Emoji) {
        commands.draw_text(segment.text, current_x, line.baseline_y + dy,
                           font_name, block.font_size, block.bold, color);
        size_t count = 0;
        size_t pos = 0;
        while (pos < segment.text.size()) {
          (void)utf8_next_scalar(segment.text, pos);
          count++;
        }
        current_x += static_cast<float>(count) * block.font_size;
      } else {
        ComputedStyle measure_style;
        measure_style.font_family = block.font_family;
        measure_style.font_size = block.font_size;
        measure_style.font_weight =
            block.bold ? FontWeight::Bold : FontWeight::Normal;
        measure_style.letter_spacing = block.letter_spacing;
        measure_style.word_spacing = 0.0f;
        measure_style.tab_size = block.tab_size;
        if (block.tabular_nums) {
          measure_style.variables[Symbol("--font-variant-numeric")] =
              "tabular-nums";
        }
        const float effective_word_spacing =
            block.word_spacing + line.justify_spacing;
        const bool has_tab = segment.text.find('\t') != std::string::npos;
        if (effective_word_spacing <= 0.0f && !has_tab) {
          commands.draw_text(segment.text, current_x, line.baseline_y + dy,
                             font_name, block.font_size, block.bold, color);
          current_x += approximate_text_width(&measure_style, segment.text);
        } else {
          size_t run_start = 0;
          for (size_t j = 0; j <= segment.text.size(); ++j) {
            const bool at_end = j == segment.text.size();
            const bool at_space =
                !at_end &&
                std::isspace(static_cast<unsigned char>(segment.text[j]));
            if (!at_end && !at_space) {
              continue;
            }
            if (j > run_start) {
              const std::string run =
                  segment.text.substr(run_start, j - run_start);
              commands.draw_text(run, current_x, line.baseline_y + dy,
                                 font_name, block.font_size, block.bold, color);
              current_x += approximate_text_width(&measure_style, run);
            }
            if (at_space) {
              current_x += approximate_text_width(
                               &measure_style,
                               std::string(1, segment.text[j])) +
                           effective_word_spacing;
              run_start = j + 1;
            }
          }
        }
      }
      if (i + 1 < segments.size()) {
        current_x += block.letter_spacing;
      }
    }
  };

  for (const auto& line : block.lines) {
    if (line.text.empty()) {
      continue;
    }

    for (const auto& shadow : block.text_shadows) {
      if (shadow.color.a <= 0.0f) {
        continue;
      }
      const bool use_blur = commands.capabilities().blur && shadow.blur_radius > 0.0f;
      if (use_blur) {
        commands.save();
        commands.set_blur(gUIkits::graphics::BlurFilter(shadow.blur_radius));
      }
      emit_line_segments(line, shadow.color, shadow.offset_x,
                         shadow.offset_y);
      if (use_blur) {
        commands.restore();
      }
    }
    emit_line_segments(line, block.color, 0.0f, 0.0f);

    if (block.overline && line.width > 0.0f) {
      emit_text_decoration_line(commands, line.x, line.baseline_y,
                                line.x + line.width, block.decoration_color,
                                block.decoration_thickness,
                                block.decoration_style);
    }
    if (block.underline && line.width > 0.0f) {
      const float underline_y =
          line.baseline_y + block.font_size + block.underline_offset;
      emit_text_decoration_line(commands, line.x, underline_y,
                                line.x + line.width, block.decoration_color,
                                block.decoration_thickness,
                                block.decoration_style);
    }
    if (block.line_through && line.width > 0.0f) {
      const float strike_y =
          line.baseline_y + block.font_size * 0.5f + block.line_through_offset;
      emit_text_decoration_line(commands, line.x, strike_y,
                                line.x + line.width, block.decoration_color,
                                block.decoration_thickness,
                                block.decoration_style);
    }
  }
}

} // namespace gUIkits
