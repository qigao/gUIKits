#include <gUIkits/renderer.h>
#include <gUIkits/text_util.h>
#include <graphics/detail/grapheme.h>

namespace gUIkits {
namespace {
constexpr std::size_t max_sequence = 128;
constexpr std::string_view emoji_selector = "\xef\xb8\x8f";

bool private_glyph(std::string_view bytes) {
  std::size_t cursor = 0;
  unicode_scalar scalar{};
  if (unicode_utf8_next(vstr_from_buf(bytes.data(),bytes.size()),&cursor,&scalar) != SALTS_UNICODE_OK ||
      cursor != bytes.size()) return false;
  const auto cp = scalar.value;
  return (cp >= 0xe000 && cp <= 0xf8ff) || (cp >= 0xf0000 && cp <= 0xffffd) ||
         (cp >= 0x100000 && cp <= 0x10fffd);
}
} // namespace

bool Renderer::register_emoji_font(const std::string& path, std::string_view sequences) {
  if (path.empty() || sequences.empty() || sequences.size() > 1024 * 1024) return false;
  auto next = std::make_shared<EmojiMapping>();
  next->family = get_emoji_font_name();
  while (!sequences.empty()) {
    const auto end = sequences.find('\n');
    auto line = sequences.substr(0,end);
    sequences.remove_prefix(end == sequences.npos ? sequences.size() : end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const auto tab = line.find('\t');
    if (!tab || tab > max_sequence || next->aliases.size() == 8192) return false;
    const auto key = line.substr(0,tab), value = line.substr(tab + 1);
    std::size_t cursor = 0;
    vstr cluster{};
    if (graphics::unicode_text::next_cluster(key,&cursor,&cluster) != SALTS_UNICODE_OK ||
        cursor != key.size() || !private_glyph(value) || !has_emoji(std::string(key)) ||
        !next->aliases.emplace(key,value).second) return false;
  }
  if (!flex_renderer_->register_font(next->family,path)) return false;
  emoji_ = std::move(next);
  ++font_revision_;
  return true;
}

// Map only on the last hop to the graphics backend. Text editing, selection,
// command recording, accessibility and the original stream keep their UTF-8.
const std::string& Renderer::EmojiMapping::map(const std::string& text, std::string& storage) const {
  std::size_t cursor = 0, copied = 0;
  vstr cluster{};
  while (cursor < text.size()) {
    const auto start = cursor;
    if (graphics::unicode_text::next_cluster(text,&cursor,&cluster) != SALTS_UNICODE_OK)
      return text; // Preserve the backend's handling of malformed input.
    if (cluster.len > max_sequence) continue;
    auto key = text.substr(start,cluster.len);
    auto found = aliases.find(key);
    if (found == aliases.end()) {
      // Emoji fonts often omit VS16 in ligature rules. Never strip VS15
      // (explicit text presentation), nor alter an unrecognized sequence.
      auto pos = key.find(emoji_selector);
      if (pos == key.npos) continue;
      do {
        key.erase(pos,emoji_selector.size());
        pos = key.find(emoji_selector,pos);
      } while (pos != key.npos);
      found = aliases.find(key);
      if (found == aliases.end() && (utf8_scalar_count(key) != 1 || !has_emoji(key))) continue;
    }
    storage.append(text,copied,start - copied);
    storage += found == aliases.end() ? key : found->second;
    copied = cursor;
  }
  if (!copied) return text;
  storage.append(text,copied,text.size() - copied);
  return storage;
}
} // namespace gUIkits
