#include <gUIkits/tailwindcss.h>

#include "tailwindcss_internal.h"

#include <gUIkits/json_value.h>

#include <locale>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace gUIkits::tailwind {

namespace detail {

std::string quote_json_value(const gUIkits::JsonValue& value) {
  if (value.is_boolean()) {
    return value.get<bool>() ? "true" : "false";
  }
  if (value.is_number_integer()) {
    return std::to_string(value.get<long long>());
  }
  if (value.is_number_float()) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << value.get<double>();
    return out.str();
  }
  return value.get<std::string>();
}

}  // namespace detail

namespace {

const gUIkits::JsonValue& catalog_tokens(const gUIkits::JsonValue& utility_catalog) {
  if (!utility_catalog.contains("tokens") ||
      !utility_catalog.at("tokens").is_object()) {
    throw std::runtime_error(
        "utility catalog must contain an object named 'tokens'");
  }
  return utility_catalog.at("tokens");
}

}  // namespace

std::vector<std::string> find_missing_tokens(
    const gUIkits::JsonValue& utility_catalog,
    const std::vector<std::string>& class_tokens) {
  const auto& tokens = catalog_tokens(utility_catalog);
  std::vector<std::string> missing;
  std::unordered_set<std::string> seen;
  for (const auto& class_token : class_tokens) {
    if (seen.insert(class_token).second &&
        tokens.find(class_token) == tokens.end()) {
      missing.push_back(class_token);
    }
  }
  return missing;
}

}  // namespace gUIkits::tailwind
