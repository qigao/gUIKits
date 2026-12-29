#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace gChart {

// Mirrors echarts/src/data/SeriesData.ts & DataStore.ts
struct DataItem {
    int rawIndex = 0;
    std::string id;
    std::string name;
    // Multi-dimensional numeric values (e.g., [x, y], [open, close, low, high], [min, q1, median, q3, max], [x, y, val])
    std::vector<double> values;
    // String values per dimension when categorical
    std::vector<std::string> strValues;
    // Raw JSON item (for itemStyle, label, extra fields, GeoJSON geometry, image url, etc.)
    Option rawItem;

    // Stacked value range [stackStart, stackEnd] computed by dataStack processor
    bool isStacked = false;
    double stackBase = 0.0;
    double stackResult = 0.0;

    // Per-item visual overrides populated by visual stage
    std::optional<zr::Color> visualColor;
    std::optional<float> visualSize;
    std::string visualSymbol;
    bool filteredOut = false;
    // Index of the single measurement in a named/ordinal row. A coordinate
    // tuple has no implicit dimension, even when it carries a display name.
    int scalarDimension = -1;

    double primaryValue() const {
        if (values.empty()) return std::numeric_limits<double>::quiet_NaN();
        return values.size() == 1 ? values[0] : values.back();
    }

    double dimValue(std::size_t dim) const {
        if (dim >= values.size()) return std::numeric_limits<double>::quiet_NaN();
        return values[dim];
    }

    std::string dimString(std::size_t dim) const {
        if (dim < strValues.size() && !strValues[dim].empty()) return strValues[dim];
        return name;
    }
};

/// Zero-JSON columnar numeric buffer for high-frequency / large-dataset series.
/// Layout conventions match ECharts:
///  - 1 column:  [y] (x implicitly 0..N-1)
///  - 2 columns: [x, y]
///  - 4 columns: [open, close, low, high] (candlestick/OHLC)
///  - N columns: arbitrary N-dimensional numeric tuple
struct TypedSeriesData {
    std::vector<std::vector<double>> columns;
    std::vector<std::string> labels;

    std::size_t rowCount() const noexcept {
        return columns.empty() ? 0 : columns[0].size();
    }
    bool empty() const noexcept { return rowCount() == 0; }
};

class SeriesData {
public:
    SeriesData() = default;

    // Build SeriesData from series option `data` or resolved `dataset` rows + `encode`
    void initFromOption(const Option& seriesOpt,
                        const Option* datasetSource = nullptr,
                        const Option* xAxisCategories = nullptr,
                        const Option* yAxisCategories = nullptr);

    // Zero-JSON typed columnar ingestion & incremental append fast paths
    void initFromTyped(const TypedSeriesData& typed);
    void appendTyped(const TypedSeriesData& typed);

    std::size_t count() const { return items_.size(); }
    bool empty() const { return items_.empty(); }

    DataItem& item(std::size_t idx) { return items_[idx]; }
    const DataItem& item(std::size_t idx) const { return items_[idx]; }
    std::vector<DataItem>& items() { return items_; }
    const std::vector<DataItem>& items() const { return items_; }

    Extent getDataExtent(std::size_t dim, bool useStack = false) const;

    const std::vector<std::string>& dimensionNames() const { return dimNames_; }

    // Series-level visual properties populated by visual stage
    zr::Color seriesColor{0.31f, 0.44f, 0.87f, 1.0f};
    std::string seriesSymbol = "emptyCircle";
    float seriesSymbolSize = 6.0f;

private:
    std::vector<std::string> dimNames_;
    std::vector<DataItem> items_;
};

} // namespace gChart
