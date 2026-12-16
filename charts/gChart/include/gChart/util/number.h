#pragma once

#include "gChart/util/types.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace gChart::util {

// Parse number or percentage string (e.g. "50%", 120, "120px") relative to allValue.
// Mirrors echarts/src/util/number.ts#parsePercent
inline double parsePercent(const Option& val, double allValue, double fallback = 0.0) {
    if (val.is_number()) {
        const double n = val.get<double>();
        return std::isfinite(n) ? n : fallback;
    }
    if (val.is_string()) {
        std::string s = val.get<std::string>();
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
        std::size_t start = 0;
        while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) ++start;
        s = s.substr(start);
        if (s.empty()) return fallback;

        bool isPct = false;
        if (s.back() == '%') {
            isPct = true;
            s.pop_back();
        } else if (s.size() >= 2 && s[s.size() - 2] == 'p' && s[s.size() - 1] == 'x') {
            s.resize(s.size() - 2);
        }
        std::istringstream in(s);
        in.imbue(std::locale::classic());
        double num = 0.0;
        if (in >> num && (in >> std::ws).eof() && std::isfinite(num)) {
            return isPct ? (num * 0.01 * allValue) : num;
        }
    }
    return fallback;
}

inline double linearMap(double val, double d0, double d1, double r0, double r1, bool clamp = false) {
    const double dSpan = d1 - d0;
    const double rSpan = r1 - r0;
    if (std::abs(dSpan) < 1e-12) return (r0 + r1) * 0.5;
    double t = (val - d0) / dSpan;
    if (clamp) t = std::clamp(t, 0.0, 1.0);
    return r0 + t * rSpan;
}

inline double quantityExponent(double val) {
    if (val == 0.0 || !std::isfinite(val)) return 0.0;
    return std::floor(std::log10(std::abs(val)));
}

// Mirrors echarts/src/util/number.ts#nice
inline double nice(double val, bool roundUp) {
    if (!std::isfinite(val) || val == 0.0) return 0.0;
    const double sign = val < 0.0 ? -1.0 : 1.0;
    const double absVal = std::abs(val);
    const double exp10 = std::pow(10.0, quantityExponent(absVal));
    const double f = absVal / exp10; // in [1, 10)
    double nf = 1.0;
    if (roundUp) {
        if (f < 1.5) nf = 1.0;
        else if (f < 2.5) nf = 2.0;
        else if (f < 4.0) nf = 3.0;
        else if (f < 7.0) nf = 5.0;
        else nf = 10.0;
    } else {
        if (f <= 1.0) nf = 1.0;
        else if (f <= 2.0) nf = 2.0;
        else if (f <= 3.0) nf = 3.0;
        else if (f <= 5.0) nf = 5.0;
        else nf = 10.0;
    }
    return sign * nf * exp10;
}

inline double roundTo(double val, int precision) {
    if (!std::isfinite(val)) return 0.0;
    precision = std::clamp(precision, 0, 12);
    const double factor = std::pow(10.0, static_cast<double>(precision));
    const double res = std::round(val * factor) / factor;
    return std::abs(res) < 1e-12 ? 0.0 : res;
}

inline int getIntervalPrecision(double interval) {
    if (!std::isfinite(interval) || interval == 0.0) return 0;
    const double exp = quantityExponent(interval);
    return (std::max)(0, static_cast<int>(-exp) + 2);
}

inline std::optional<double> tryParseTimestampMs(std::string_view s) {
    // Parse ISO-8601 date / datetime strings: YYYY-MM-DD, YYYY/MM/DD, YYYY-MM-DD HH:MM(:SS), YYYY-MM-DDTHH:MM(:SS)
    if (s.size() < 8) return std::nullopt;
    int y = 0, m = 0, d = 0, hh = 0, mm = 0, ss = 0;
    const std::string str(s);
    int matched = std::sscanf(str.c_str(), "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss);
    if (matched < 3) matched = std::sscanf(str.c_str(), "%d-%d-%d %d:%d:%d", &y, &m, &d, &hh, &mm, &ss);
    if (matched < 3) matched = std::sscanf(str.c_str(), "%d/%d/%d %d:%d:%d", &y, &m, &d, &hh, &mm, &ss);
    if (matched < 3 || y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return std::nullopt;
    if (matched < 4) hh = 0;
    if (matched < 5) mm = 0;
    if (matched < 6) ss = 0;
    // Howard Hinnant civil -> epoch days
    int cy = y - (m <= 2 ? 1 : 0);
    const int era = (cy >= 0 ? cy : cy - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(cy - era * 400);
    const unsigned doy = (153 * (static_cast<unsigned>(m) + (m > 2 ? -3 : 9)) + 2) / 5 + static_cast<unsigned>(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const long long days = static_cast<long long>(era) * 146097LL + static_cast<long long>(doe) - 719468LL;
    const long long totalSecs = days * 86400LL + static_cast<long long>(hh) * 3600LL +
                                static_cast<long long>(mm) * 60LL + static_cast<long long>(ss);
    return static_cast<double>(totalSecs) * 1000.0;
}

inline std::optional<double> tryToNumber(const Option& v) {
    if (v.is_number()) {
        const double d = v.get<double>();
        return std::isfinite(d) ? std::optional<double>(d) : std::nullopt;
    }
    if (v.is_string()) {
        const auto& s = v.get_ref<const std::string&>();
        if (s.empty() || s == "-") return std::nullopt;
        std::istringstream in(s);
        in.imbue(std::locale::classic());
        double d = 0.0;
        if (in >> d && (in >> std::ws).eof() && std::isfinite(d)) {
            return d;
        }
    }
    return std::nullopt;
}

} // namespace gChart::util
