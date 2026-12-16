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

std::string formatCompact(double value, int maxDecimals) {
    if (!std::isfinite(value)) return "0";
    const double absV = std::abs(value);
    const char* suffix = "";
    double scaled = value;
    if (absV >= 1e9) { scaled = value / 1e9; suffix = "B"; }
    else if (absV >= 1e6) { scaled = value / 1e6; suffix = "M"; }
    else if (absV >= 1e3) { scaled = value / 1e3; suffix = "K"; }
    return formatNumber(scaled, maxDecimals) + suffix;
}

namespace {

bool tryParseNumber(std::string_view s, double& out) {
    std::string clean;
    clean.reserve(s.size());
    for (char ch : s) {
        if (ch == ',' || ch == ' ') continue;
        clean.push_back(ch);
    }
    if (clean.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(clean.c_str(), &end);
    if (end == clean.c_str() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

std::string formatFixed(double value, int decimals) {
    if (!std::isfinite(value)) return "0";
    if (decimals < 0) decimals = 0;
    if (decimals > 8) decimals = 8;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(decimals) << value;
    return out.str();
}

std::string addCommasFixed(double value, int decimals) {
    std::string raw = formatFixed(value, decimals);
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

} // namespace

std::string formatWithPipe(std::string_view rawValue, std::string_view modifier) {
    double num = 0.0;
    if (!tryParseNumber(rawValue, num)) return std::string(rawValue);

    std::string_view name = modifier;
    std::string_view arg;
    if (const auto lp = modifier.find('('); lp != std::string_view::npos && modifier.back() == ')') {
        name = modifier.substr(0, lp);
        arg = modifier.substr(lp + 1, modifier.size() - lp - 2);
    }

    auto parseInt = [](std::string_view s, int fallback) {
        if (s.empty()) return fallback;
        try { return std::stoi(std::string(s)); } catch (...) { return fallback; }
    };

    if (name == "fixed") {
        return formatFixed(num, parseInt(arg, 2));
    }
    if (name == "comma") {
        if (!arg.empty()) return addCommasFixed(num, parseInt(arg, 2));
        return addCommas(num);
    }
    if (name == "compact") {
        return formatCompact(num, parseInt(arg, 1));
    }
    if (name == "percent") {
        const int dec = parseInt(arg, 1);
        return formatFixed(num, dec) + "%";
    }
    if (name == "sign") {
        const std::string body = arg.empty() ? formatNumber(num, 2) : formatFixed(num, parseInt(arg, 2));
        return (num > 0.0 ? "+" : "") + body;
    }
    if (name == "currency") {
        std::string sym = "$";
        int dec = 2;
        if (!arg.empty()) {
            const auto comma = arg.find(',');
            if (comma == std::string_view::npos) {
                sym = std::string(arg);
            } else {
                sym = std::string(arg.substr(0, comma));
                dec = parseInt(arg.substr(comma + 1), 2);
            }
        }
        const bool neg = num < 0.0;
        return (neg ? "-" : "") + sym + addCommasFixed(std::abs(num), dec);
    }
    return std::string(rawValue);
}

std::string formatTemplate(std::string_view tpl,
                           std::string_view seriesName,
                           std::string_view dataName,
                           std::string_view valueStr,
                           std::string_view percentStr) {
    std::string out;
    out.reserve(tpl.size() + 32);
    for (std::size_t i = 0; i < tpl.size(); ++i) {
        if (tpl[i] == '{') {
            const auto close = tpl.find('}', i + 1);
            if (close != std::string_view::npos && close > i + 1) {
                const std::string_view token = tpl.substr(i + 1, close - i - 1);
                const auto pipe = token.find('|');
                const std::string_view key = pipe == std::string_view::npos ? token : token.substr(0, pipe);
                const std::string_view mod = pipe == std::string_view::npos ? std::string_view{} : token.substr(pipe + 1);

                bool matched = true;
                std::string_view resolved;
                if (key == "a") resolved = seriesName;
                else if (key == "b") resolved = dataName;
                else if (key == "c" || key == "value") resolved = valueStr;
                else if (key == "d") resolved = percentStr;
                else matched = false;

                if (matched) {
                    if (!mod.empty()) out += formatWithPipe(resolved, mod);
                    else out += resolved;
                    i = close;
                    continue;
                }
            }
        }
        out.push_back(tpl[i]);
    }
    return out;
}

} // namespace gChart::util
