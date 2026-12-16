#pragma once

#include <string>
#include <string_view>

namespace gChart::util {

std::string formatNumber(double value, int maxDecimals = 2);
std::string addCommas(double value);

// Format ECharts tooltip/label template string with {a}=series, {b}=name, {c}=value, {d}=percent
std::string formatTemplate(std::string_view tpl,
                           std::string_view seriesName,
                           std::string_view dataName,
                           std::string_view valueStr,
                           std::string_view percentStr = "");

} // namespace gChart::util
