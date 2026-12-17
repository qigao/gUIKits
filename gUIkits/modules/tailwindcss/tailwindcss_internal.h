#pragma once

#include <gUIkits/json_value.h>

#include <string>

namespace gUIkits::tailwind::detail {

std::string replace_all(std::string text, const std::string& needle,
                        const std::string& replacement);
std::string pseudo_for_state(const std::string& state);
std::string quote_json_value(const gUIkits::JsonValue& value);

}  // namespace gUIkits::tailwind::detail
