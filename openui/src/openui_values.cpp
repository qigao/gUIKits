#include "openui_values.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace openui::detail::openui_values {
namespace {
void require(bool ok, const char* why) {
  if (!ok) throw std::invalid_argument(why);
}
} // namespace

std::string dump(const json_value_t* value) {
  require(value != nullptr, "Missing value");
  size_t len = 0;
  std::unique_ptr<char, decltype(&json_serialize_free)> bytes(json_serialize(value, &len), json_serialize_free);
  if (!bytes) throw std::bad_alloc();
  require(len <= limit, "Value exceeds 64 KiB");
  return {bytes.get(), len};
}
std::string quote(std::string_view value) {
  Json str(json_create_string_n(value.data(), value.size()), json_free);
  return dump(str.get());
}
Json parse(std::string_view value) {
  require(!value.empty() && value.size() <= limit, "Invalid value size");
  Json result(json_parse(value.data(), value.size()), json_free);
  require(bool(result), "Invalid literal");
  return result;
}
std::string string_value(const json_value_t* value) {
  require(json_type(value) == JSON_STRING, "Expected string");
  return {json_string(value), json_string_len(value)};
}

std::string number(double n) {
  require(std::isfinite(n), "Nonfinite result");
  Json value(json_create_number(n), json_free);
  return dump(value.get());
}

double numeric(const json_value_t* node) {
  require(json_type(node) == JSON_NUMBER, "Expected number");
  return json_number(node);
}

bool truth(const std::string& text) {
  if (text.empty() || text == "false" || text == "null" || text == "\"\"") return false;
  if (text.front() == '-' || text.front() == '0') return numeric(parse(text).get()) != 0;
  return true;
}

static std::string display_value(const json_value_t* value) {
  if (!value || json_type(value) == JSON_NULL) return {};
  if (json_type(value) == JSON_OBJECT) return "[object Object]";
  if (json_type(value) == JSON_ARRAY) {
    std::string text;
    for (size_t i = 0; i < json_array_size(value); ++i) {
      if (i) text += ',';
      text += display_value(json_array_get(value, i));
      require(text.size() <= limit, "String limit");
    }
    return text;
  }
  if (json_type(value) == JSON_STRING) return string_value(value);
  if (json_type(value) != JSON_NUMBER) return dump(value);
  // The JSON writer uses 17 digits for round trips. In labels, use the
  // shortest representation so @Round(7.333, 1) displays as 7.3.
  const auto n = json_number(value);
  if (n == 0) return "0";
  char buffer[48];
  auto format = std::abs(n) >= 1e-6 && std::abs(n) < 1e21
      ? std::chars_format::fixed : std::chars_format::scientific;
  auto result = std::to_chars(buffer, buffer + sizeof(buffer), n, format);
  require(result.ec == std::errc{}, "Number formatting failed");
  std::string text(buffer, result.ptr);
  if (auto i = text.find("e-0"); i != text.npos) text.erase(i + 2, 1);
  return text;
}

// Use the whitespace set accepted by Number(string). User input may
// include a non-breaking space or a full-width space after a pasted number.
static bool space(unsigned cp) {
  return (cp >= 9 && cp <= 13) || cp == 32 || cp == 0xa0 || cp == 0x1680 ||
         (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 ||
         cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff;
}

static std::optional<double> parse_number(std::string_view s) {
  constexpr auto spaces = " \t\r\n\f\v";
  const auto start = s.find_first_not_of(spaces);
  if (start == s.npos) return 0;
  s = s.substr(start, s.find_last_not_of(spaces) - start + 1);
  if (static_cast<unsigned char>(s.front()) > 127 || static_cast<unsigned char>(s.back()) > 127) {
    auto rest = vstr_from_buf(s.data(), s.size());
    size_t first = s.npos, last = 0;
    while (rest.len) {
      const size_t offset = s.size() - rest.len;
      uint32_t scalar = 0;
      if (!vstr_utf8_next(&rest, &scalar)) return {};
      if (space(scalar)) continue;
      if (first == s.npos) first = offset;
      last = s.size() - rest.len;
    }
    if (first == s.npos) return 0;
    s = s.substr(first, last - first);
  }
  double result = 0;
  if (s.size() > 2 && s[0] == '0') {
    const auto prefix = s[1];
    const int base = (prefix == 'x' || prefix == 'X') ? 16 : (prefix == 'o' || prefix == 'O') ? 8 :
                     (prefix == 'b' || prefix == 'B') ? 2 : 0;
    if (base) {
      for (const char c : s.substr(2)) {
        const int digit = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                          (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 16;
        if (digit >= base) return {};
        result = result * base + digit;
        if (!std::isfinite(result)) return {};
      }
      return result;
    }
  }
  if (s.front() == '+') {
    s.remove_prefix(1);
    if (s.empty() || s.front() == '-') return {};
  }
  auto parsed = std::from_chars(s.data(), s.data() + s.size(), result);
  if (parsed.ec != std::errc{} || parsed.ptr != s.data() + s.size() || !std::isfinite(result)) return {};
  return result;
}

std::optional<double> as_number(const json_value_t* v) {
  if (!v) return {};
  if (json_type(v) == JSON_NUMBER) return json_number(v);
  if (json_type(v) == JSON_BOOL) return json_bool(v) ? 1.0 : 0.0;
  if (json_type(v) == JSON_STRING) return parse_number({json_string(v), json_string_len(v)});
  return {};
}

static bool collection(const json_value_t* v) {
  return v && (json_type(v) == JSON_ARRAY || json_type(v) == JSON_OBJECT);
}

// The right operand of @Filter stays constant for every row. In particular,
// converting a long string to a number should happen only once per filter.
struct Operand {
  const json_value_t* value;
  std::optional<std::string> display;
  std::optional<double> number;
  bool parsed = false;

  const std::string& text() {
    if (!display) display = display_value(value);
    return *display;
  }
  std::optional<double> numeric() {
    if (!parsed) {
      number = collection(value) ? parse_number(text()) : as_number(value);
      parsed = true;
    }
    return number;
  }
};

// Both sides being strings is significant, e.g. "01" != "1" while "01" == 1.
static bool equal(const json_value_t* a, Operand& right, bool same_reference) {
  const auto* b = right.value;
  if (!a || json_type(a) == JSON_NULL) return !b || json_type(b) == JSON_NULL;
  if (!b || json_type(b) == JSON_NULL) return false;
  if (collection(a) && collection(b)) return same_reference;
  auto textual = [](const json_value_t* v) { return json_type(v) == JSON_STRING || collection(v); };
  if (textual(a) && textual(b)) return display_value(a) == right.text();
  const auto x = collection(a) ? parse_number(display_value(a)) : as_number(a);
  const auto y = right.numeric();
  return x && y && *x == *y;
}

std::string binary(std::string_view op, const std::string& a, const std::string& b, bool same_reference) {
  auto left = parse(a), right = parse(b);
  if (op == "==" || op == "!=") {
    Operand other{right.get()};
    return equal(left.get(), other, same_reference) == (op == "==") ? "true" : "false";
  }
  if (op == "+" && (a.front() == '"' || b.front() == '"'))
    return quote(display_value(left.get()) + display_value(right.get()));
  const auto x = as_number(left.get()).value_or(0), y = as_number(right.get()).value_or(0);
  if (op == "+") return number(x + y);
  if (op == "-") return number(x - y);
  if (op == "*") return number(x * y);
  if (op == "/") return y == 0 ? "0" : number(x / y);
  if (op == "%") return y == 0 ? "0" : number(std::fmod(x, y));
  return (op == "<" ? x < y : op == ">" ? x > y : op == "<=" ? x <= y : x >= y) ? "true" : "false";
}

// Read JSON data only. A property is never resolved on a prototype or
// interpreted as a component or executable step. For strings the reference
// counts UTF-16 code units. A lone surrogate has no valid UTF-8 encoding.
static const json_value_t* property(const json_value_t* object, std::string_view key, Json& scratch) {
  if (!object) return nullptr;
  if (json_type(object) == JSON_OBJECT)
    return json_object_get_v(object, vstr_from_buf(key.data(), key.size()));
  const auto length = key == "length";
  size_t index = 0;
  if (!length) {
    if (key.empty() || (key.size() > 1 && key.front() == '0')) return nullptr;
    const auto end = key.data() + key.size();
    auto result = std::from_chars(key.data(), end, index);
    if (result.ec != std::errc{} || result.ptr != end) return nullptr;
  }
  if (json_type(object) == JSON_ARRAY) {
    if (!length) return index < json_array_size(object) ? json_array_get(object, index) : nullptr;
    scratch.reset(json_create_number(static_cast<double>(json_array_size(object))));
    return scratch.get();
  }
  if (json_type(object) != JSON_STRING) return nullptr;
  auto rest = json_string_v(object);
  size_t units = 0;
  while (rest.len) {
    const auto before = rest;
    uint32_t scalar = 0;
    require(vstr_utf8_next(&rest, &scalar) != 0, "Invalid string");
    const bool pair = scalar > 0xffff;
    if (!length && units == index && !pair) {
      scratch.reset(json_create_string_n(before.data, before.len - rest.len));
      return scratch.get();
    }
    units += pair ? 2 : 1;
    if (!length && units > index) return nullptr;
  }
  if (!length) return nullptr;
  scratch.reset(json_create_number(static_cast<double>(units)));
  return scratch.get();
}

static std::string get(const json_value_t* object, std::string_view key, std::string* origin) {
  Json scratch(nullptr, json_free);
  const auto* result = property(object, key, scratch);
  if (origin && !origin->empty() && collection(result)) *origin += "[" + quote(key) + "]";
  return result ? dump(result) : "null";
}

std::string member(const json_value_t* object, const std::string& key, std::string* origin) {
  if (json_type(object) != JSON_ARRAY || key == "length") return get(object, key, origin);
  if (origin) origin->clear(); // Projecting a column creates a fresh array.
  std::string list = "[";
  for (size_t i = 0; i < json_array_size(object); ++i)
    append_item(list, get(json_array_get(object, i), key, nullptr));
  return list + "]";
}

std::string indexed(const json_value_t* object, const json_value_t* index, std::string* origin) {
  if (json_type(object) == JSON_NULL || json_type(index) == JSON_NULL) return "null";
  if (json_type(object) != JSON_ARRAY) return get(object, display_value(index), origin);
  const auto n = as_number(index).value_or(0);
  if (n < 0 || n >= static_cast<double>(json_array_size(object)) || std::trunc(n) != n) return "null";
  const auto i = static_cast<size_t>(n);
  const auto* result = json_array_get(object, i);
  if (origin && !origin->empty() && collection(result)) *origin += "[" + std::to_string(i) + "]";
  return dump(result);
}

static bool matches_filter(const json_value_t* field, std::string_view op, Operand& target) {
  if (op == "contains") return display_value(field).find(target.text()) != std::string::npos;
  if (op == "==" || op == "!=") return equal(field, target, false) == (op == "==");
  const auto x = as_number(field).value_or(0);
  const auto y = collection(target.value) ? 0. : target.numeric().value_or(0);
  return op == "<" ? x < y : op == ">" ? x > y : op == "<=" ? x <= y : x >= y;
}

// A deterministic subset of English collation for identifiers, product
// names and labels. Compare spelling before case. Stop at ASCII so that a
// locale installed on the host cannot change the order of a saved report.
static std::string primary_key(std::string text) {
  static const auto weights = [] {
    std::array<char,128> table{};
    for (size_t i = 0; i < table.size(); ++i) table[i] = static_cast<char>(i);
    for (size_t i = 'A'; i <= 'Z'; ++i) table[i] = static_cast<char>(i + ('a' - 'A'));
    unsigned weight = 1;
    for (auto c : std::string_view(R"order( _-,;:!?.'"()[]{}@*/\&#%`^+<=>|~$)order"))
      table[static_cast<unsigned char>(c)] = static_cast<char>(weight++);
    return table;
  }();
  for (char& c : text) {
    const auto i = static_cast<unsigned char>(c);
    if (i < weights.size()) c = weights[i];
  }
  return text;
}

struct SortRow {
  const json_value_t* value;
  std::string text, key;
  std::optional<double> numeric;

  SortRow(const json_value_t* row, const json_value_t* field)
      : value(row), text(display_value(field)) {
    if (!text.empty() && field && json_type(field) != JSON_BOOL) numeric = as_number(field);
    // Use one place for all numeric values, even in mixed columns. Comparing
    // pairs alternately by number and by spelling would not be transitive.
    key = numeric ? "0" : primary_key(text);
  }
  bool operator<(const SortRow& other) const {
    if (numeric && other.numeric) return *numeric < *other.numeric;
    if (key != other.key) return key < other.key;
    if (numeric || other.numeric) return numeric.has_value();
    return text > other.text; // Lowercase before uppercase on equal spellings.
  }
};

void append_item(std::string& list, const std::string& item) {
  if (list.size() > 1) list += ',';
  require(list.size() + item.size() < limit, "Collection limit");
  list += item;
}

std::string select_rows(const json_value_t* rows, const std::string& field,
                        const std::string& mode, const json_value_t* target) {
  require(field.size() <= 256 && field.find('\0') == field.npos &&
          (field.empty() || field.back() != '.'), "Invalid field path");
  std::vector<std::string> path;
  for (size_t i = 0; i < field.size();) {
    auto dot = field.find('.', i);
    path.push_back(field.substr(i, dot - i));
    require(!path.back().empty() && path.size() <= 24, "Invalid field path");
    if (dot == field.npos) break;
    i = dot + 1;
  }
  if (target)
    require(mode == "==" || mode == "!=" || mode == ">" || mode == "<" || mode == ">=" ||
            mode == "<=" || mode == "contains", "Invalid filter operator");
  else require(mode == "asc" || mode == "desc", "Invalid sort direction");

  Operand needle{target};
  std::vector<SortRow> ordered;
  if (!target) ordered.reserve(json_array_size(rows));
  std::string list = "[";
  for (size_t i = 0; i < json_array_size(rows); ++i) {
    auto* row = json_array_get(rows, i);
    Json scratch(nullptr, json_free);
    const json_value_t* key = row;
    for (const auto& part : path) key = property(key, part, scratch);
    if (target) {
      if (matches_filter(key, mode, needle)) append_item(list, dump(row));
    } else ordered.emplace_back(row,key);
  }
  const bool descending = mode == "desc";
  std::stable_sort(ordered.begin(), ordered.end(), [descending](const auto& a, const auto& b) {
    return descending ? b < a : a < b;
  });
  for (const auto& row : ordered) append_item(list, dump(row.value));
  return list + "]";
}

} // namespace openui::detail::openui_values
