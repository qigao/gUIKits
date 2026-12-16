#include "gChart/util/format.h"

#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace gChart::util {

std::string formatNumber(double value, int maxDecimals) {
    if (!std::isfinite(value)) return "0";
    if (std::abs(value) < 1e-12) value = 0.0;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    if (std::abs(value - std::round(value)) < 1e-9 && std::abs(value) < 1e12) {
        out << static_cast<long long>(std::llround(value));
        return out.str();
    }
    out << std::fixed << std::setprecision(maxDecimals) << value;
    std::string s = out.str();
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

std::string addCommas(double value) {
    std::string raw = formatNumber(value, 2);
    const bool neg = !raw.empty() && raw[0] == '-';
    std::string body = neg ? raw.substr(1) : raw;
    const auto dot = body.find('.');
    std::string intPart = dot == std::string::npos ? body : body.substr(0, dot);
    std::string fracPart = dot == std::string::npos ? "" : body.substr(dot);
    std::string grouped;
    for (std::size_t i = 0; i < intPart.size(); ++i) {
        if (i > 0 && (intPart.size() - i) % 3 == 0) grouped.push_back(',');
        grouped.push_back(intPart[i]);
    }
    return (neg ? "-" : "") + grouped + fracPart;
}

std::string formatTemplate(std::string_view tpl,
                           std::string_view seriesName,
                           std::string_view dataName,
                           std::string_view valueStr,
                           std::string_view percentStr) {
    std::string out;
    out.reserve(tpl.size() + 32);
    for (std::size_t i = 0; i < tpl.size(); ++i) {
        if (tpl[i] == '{' && i + 2 < tpl.size() && tpl[i + 2] == '}') {
            const char key = tpl[i + 1];
            if (key == 'a') { out += seriesName; i += 2; continue; }
            if (key == 'b') { out += dataName; i += 2; continue; }
            if (key == 'c') { out += valueStr; i += 2; continue; }
            if (key == 'd') { out += percentStr; i += 2; continue; }
        }
        out.push_back(tpl[i]);
    }
    return out;
}

} // namespace gChart::util
