#include "openui_internal.h"

#include <json_parser.h>
#include <algorithm>
#include <map>

namespace openui {
namespace {
constexpr std::string_view prefix = "]]>openui:";
constexpr std::string_view content_marker = "]]>openui:content";

bool starts(std::string_view text, std::string_view head) {
  return text.substr(0, head.size()) == head;
}

std::string encode(std::string_view text) {
  constexpr auto hex = "0123456789ABCDEF";
  std::string out;
  for (char byte : text) {
    const auto c = static_cast<unsigned char>(byte);
    if (c == ' ') out += '+';
    else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
             c == '*' || c == '-' || c == '.' || c == '_') out += char(c);
    else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

int digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

std::string decode(std::string_view text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%') {
      if (i + 2 >= text.size()) return std::string(text);
      const int a = digit(text[i + 1]), b = digit(text[i + 2]);
      if (a < 0 || b < 0) return std::string(text);
      out += char(a * 16 + b);
      i += 2;
    } else out += text[i] == '+' ? ' ' : text[i];
  }
  if (!vstr_utf8_valid(vstr_from_buf(out.data(), out.size()))) return std::string(text);
  return out;
}

OpenUIAttributes attributes(std::string_view query) {
  OpenUIAttributes result;
  std::map<std::string, size_t> indices;
  while (!query.empty()) {
    auto split = query.find('&');
    auto pair = query.substr(0, split);
    auto eq = pair.find('=');
    auto key = decode(pair.substr(0, eq));
    if (!key.empty()) {
      auto value = eq == pair.npos ? std::string{} : decode(pair.substr(eq + 1));
      auto [it, fresh] = indices.emplace(key, result.size());
      if (fresh) result.emplace_back(std::move(key), std::move(value));
      else result[it->second].second = std::move(value);
    }
    if (split == query.npos) break;
    query.remove_prefix(split + 1);
  }
  return result;
}

// A producer may restart its answer without first terminating the old line.
// Only a content marker is allowed to split a line this way.
std::string_view next_line(std::string_view& bytes) {
  for (size_t pos = 0; pos < bytes.size(); ++pos) {
    if (bytes[pos] == '\n') {
      auto line = bytes.substr(0, pos);
      bytes.remove_prefix(pos + 1);
      return line;
    }
    if (pos && bytes[pos] == ']' && starts(bytes.substr(pos), content_marker)) {
      auto tail = bytes.substr(pos + content_marker.size());
      if (tail.empty() || starts(tail, "?") || starts(tail, "\n") || starts(tail, "\r\n")) {
        auto line = bytes.substr(0, pos);
        bytes.remove_prefix(pos);
        return line;
      }
    }
  }
  return std::exchange(bytes, {});
}

struct Marker { std::string_view kind, query; };
Marker read_marker(std::string_view line) {
  if (!starts(line, prefix)) return {};
  line.remove_prefix(prefix.size());
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  auto query = line.find('?');
  auto kind = line.substr(0, query);
  if (!std::all_of(kind.begin(), kind.end(), [](char c) { return c >= 'a' && c <= 'z'; })) return {};
  return {kind, query == line.npos ? std::string_view{} : line.substr(query + 1)};
}
} // namespace

std::string build_openui_message(const OpenUIMessage& message) {
  std::string out(content_marker);
  char separator = '?';
  for (const auto& [key, value] : message.attributes) {
    out += separator;
    out += encode(key) + "=" + encode(value);
    separator = '&';
  }
  out += '\n';
  out += message.content;
  if (message.context) out += "\n]]>openui:context\n" + *message.context;
  if (message.end) out += "\n]]>openui:end";
  return out;
}

OpenUIMessage parse_openui_message(std::string_view bytes, bool streaming) {
  OpenUIMessage result;
  std::string* body = &result.content;
  bool has_line = false;
  auto close = [&] {
    if (body && !body->empty() && body->back() == '\r') body->pop_back();
  };
  for (;;) {
    const auto remaining = bytes.size();
    auto line = next_line(bytes);
    const bool last = line.size() == remaining;
    if (streaming && last && !line.empty()) {
      if (starts(prefix, line) || starts(line, prefix)) {
        close();
        break;
      }
      const auto cut = line.rfind("]]>");
      if (cut != line.npos && cut > 0 && starts(content_marker, line.substr(cut)))
        line = line.substr(0, cut);
    }
    const auto [kind, query] = read_marker(line);
    if (!kind.empty()) {
      close();
      if (kind == "end") {
        result.end = true;
        if (bytes.empty()) break;
      } else {
        has_line = false;
        if (kind == "content") {
          result = {};
          result.attributes = attributes(query);
          body = &result.content;
        } else if (kind == "context") {
          body = &result.context.emplace();
        } else body = nullptr;
      }
    } else if (body) {
      if (has_line) *body += '\n';
      body->append(line);
      has_line = true;
    }
    if (last) break;
  }
  return result;
}

std::optional<std::string> detail::checked_openui_message(const OpenUIMessage& message) {
  auto stored = build_openui_message(message);
  if (stored.size() > max_openui_message) return {};
  // Reject content that would be reinterpreted as marker lines, including
  // an inline restart. Never silently persist a different turn.
  const auto check = parse_openui_message(stored);
  if (check.content != message.content || check.context != message.context ||
      check.attributes != message.attributes || !check.end) return {};
  return stored;
}

std::optional<std::string> AgentStreamSession::openui_user_message(const AgentSnapshot& basis,
    const std::vector<std::string>& fields, std::string_view form_name) const {
  if (!basis.pending_effect || basis.pending_effect->event_type != "continue_conversation") return {};
  auto json = openui_event_json(basis, fields, form_name);
  if (!json) return {};
  // Use the same reviewed field projection as onAction, never the session's
  // entire state. Preserve an empty object in slot two for context-only turns.
  const auto& effect = *basis.pending_effect;
  auto event = gUIkits::JsonValue::parse(*json);
  auto values = gUIkits::JsonValue::array({"User clicked: " + effect.message});
  auto context = effect.params.find("context");
  if (!fields.empty() || !effect.state_variables.empty() || context != effect.params.end())
    values.push_back(std::move(event.at("formState")));
  if (context != effect.params.end()) values.push_back(context->second);
  std::string encoded;
  for (char c : values.dump()) {
    if (c == '>') encoded += "\\u003e";
    else encoded += c;
    if (encoded.size() > 64 * 1024) return {};
  }
  return detail::checked_openui_message({effect.message, std::move(encoded), {}, true});
}

bool AgentStreamSession::preview_message_tail(std::string_view& tail) {
  tail = std::string_view(source_).substr(message_end_);
  if (!reading_content_ || tail.size() > 64 * 1024 || starts(tail, prefix)) return false;
  // A restart may split a physical line, but inline context and end markers
  // are ordinary text. Scan only newly arrived bytes plus a possible "]]>".
  for (auto i = tail.find("]]>", message_checked_); i != tail.npos; i = tail.find("]]>", i + 1)) {
    auto match = tail.substr(i);
    if (starts(content_marker, match)) {
      message_checked_ = i;
      tail = tail.substr(0, i);
      return true;
    }
    if (starts(match, content_marker) &&
        (match[content_marker.size()] == '?' || match.substr(content_marker.size()) == "\r")) {
      message_checked_ = i;
      return false;
    }
  }
  message_checked_ = tail.size() > 2 ? tail.size() - 2 : 0;
  return true;
}

bool AgentStreamSession::flush_openui_message() {
  // Keep transport offsets separate from program offsets. During streaming
  // scan only newly completed lines, skipping metadata without allocating it.
  if (closed_) {
    auto final = parse_openui_message(source_);
    const bool extends = final.content.compare(0, message_content_.size(), message_content_) == 0;
    message_content_ = std::move(final.content);
    return publish_openui(extends ? program_ : nullptr, false);
  }
  std::string_view lines(source_.data() + message_offset_, message_end_ - message_offset_);
  if (!lines.empty()) message_checked_ = 0;
  message_offset_ = message_end_;
  const auto before = message_content_.size();
  bool restart = false;
  while (!lines.empty()) {
    const auto line = next_line(lines);
    const auto kind = read_marker(line).kind;
    if (kind == "content") {
      message_content_.clear();
      reading_content_ = restart = true;
    } else if (!kind.empty()) {
      if (kind != "end") reading_content_ = false;
    } else if (reading_content_) {
      message_content_.append(line);
      message_content_ += '\n';
    }
  }
  if (!restart && visible_ && message_content_.size() == before) {
    dirty_ = false;
    preview_openui();
    return valid_;
  }
  return publish_openui(restart ? nullptr : program_, false);
}
} // namespace openui
