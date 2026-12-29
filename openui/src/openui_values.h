#pragma once

#include <json_parser.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace openui::detail::openui_values {

inline constexpr size_t limit = 64 * 1024;
using Json = std::unique_ptr<json_value_t, decltype(&json_free)>;
Json parse(std::string_view value);
std::string dump(const json_value_t* value);
std::string quote(std::string_view value);
std::string string_value(const json_value_t* value);
std::string number(double n);
double numeric(const json_value_t* node);
std::optional<double> as_number(const json_value_t* value);
bool truth(const std::string& text);
std::string binary(std::string_view op, const std::string& a, const std::string& b, bool same_reference);
// Dot notation projects columns over arrays. Brackets always select one item.
std::string member(const json_value_t* object, const std::string& key, std::string* origin);
std::string indexed(const json_value_t* object, const json_value_t* index, std::string* origin);
void append_item(std::string& list, const std::string& item);
std::string select_rows(const json_value_t* rows, const std::string& field,
                        const std::string& mode, const json_value_t* target);

} // namespace openui::detail::openui_values
