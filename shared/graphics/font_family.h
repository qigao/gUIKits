#pragma once

#include <string>
#include <string_view>

namespace gUIkits::graphics {

// Consume one CSS family. A comma inside a quoted name belongs to that name.
inline std::string next_font_family(std::string_view &stack) {
  std::string name;
  char quote = 0;
  while (!stack.empty()) {
    char ch = stack.front();
    stack.remove_prefix(1);
    if (ch == '\\' && !stack.empty()) {
      name += stack.front();
      stack.remove_prefix(1);
    } else if (quote) {
      if (ch == quote) quote = 0;
      else name += ch;
    } else if (ch == '"' || ch == '\'') {
      quote = ch;
    } else if (ch == ',') {
      break;
    } else {
      name += ch;
    }
  }
  const auto first = name.find_first_not_of(" \t\r\n\f");
  if (first == std::string::npos) return {};
  return name.substr(first, name.find_last_not_of(" \t\r\n\f") - first + 1);
}

} // namespace gUIkits::graphics
