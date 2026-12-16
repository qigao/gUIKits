#pragma once

#include "gChart/json/value.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace gChart {

// ECharts declarative Option JSON object backed by Salts::JsonParser
using Option = JsonValue;

enum class Orient { Horizontal, Vertical };

enum class AxisType { Value, Category, Time, Log };

struct ScaleTick {
    double value = 0.0;
    std::string label;
};

struct Extent {
    double min = std::numeric_limits<double>::infinity();
    double max = -std::numeric_limits<double>::infinity();

    bool valid() const { return std::isfinite(min) && std::isfinite(max) && min <= max; }

    void include(double v) {
        if (!std::isfinite(v)) return;
        if (v < min) min = v;
        if (v > max) max = v;
    }

    double span() const { return valid() ? (max - min) : 0.0; }
};

inline bool isFiniteNumber(double v) { return std::isfinite(v); }

} // namespace gChart
