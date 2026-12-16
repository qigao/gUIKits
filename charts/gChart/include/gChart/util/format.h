#pragma once

#include <string>
#include <string_view>

namespace gChart::util {

std::string formatNumber(double value, int maxDecimals = 2);
std::string addCommas(double value);
std::string formatCompact(double value, int maxDecimals = 1);

// Apply pipe modifier ("fixed(2)", "comma", "comma(2)", "compact", "percent(1)",
// "currency($,2)", "sign") to a numeric or string value.
std::string formatWithPipe(std::string_view rawValue, std::string_view modifier);

// Format ECharts tooltip/label/axis template string with:
// {a}=series, {b}=name, {c}=value, {d}=percent, {value}=value,
// plus optional pipe modifiers such as {c|fixed(2)}, {value|compact}, {c|currency($,2)}.
std::string formatTemplate(std::string_view tpl,
                           std::string_view seriesName,
                           std::string_view dataName,
                           std::string_view valueStr,
                           std::string_view percentStr = "");

} // namespace gChart::util
