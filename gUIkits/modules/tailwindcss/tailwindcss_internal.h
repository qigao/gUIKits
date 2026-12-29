#pragma once

#include <gUIkits/json_value.h>

#include <string>

namespace gUIkits::tailwind::detail {

std::string quote_json_value(const gUIkits::JsonValue& value);

}  // namespace gUIkits::tailwind::detail
