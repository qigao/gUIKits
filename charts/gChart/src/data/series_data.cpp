#include "gChart/data/series_data.h"
#include "gChart/util/number.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gChart {

namespace {

std::string jsonScalarToString(const Option& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) return std::to_string(v.get<double>());
    if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
    return {};
}

double jsonToDoubleOrNaN(const Option& v) {
    if (auto num = util::tryToNumber(v)) return *num;
    if (v.is_string()) {
        if (auto ts = util::tryParseTimestampMs(v.get_ref<const std::string&>())) return *ts;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace

void SeriesData::initFromOption(const Option& seriesOpt,
                                const Option* datasetSource,
                                const Option* xAxisCategories,
                                const Option* yAxisCategories) {
    items_.clear();
    dimNames_.clear();

    const std::string seriesType = seriesOpt.value("type", std::string{});
    const bool geoScatter = (seriesType == "scatter" || seriesType == "effectScatter") &&
        seriesOpt.contains("coordinateSystem") && seriesOpt["coordinateSystem"] == "geo";
    if (geoScatter) {
        // A Cartesian category axis elsewhere in the chart must not turn a
        // region name into an ordinal longitude.
        xAxisCategories = nullptr;
        yAxisCategories = nullptr;
    }
    const Option* dataArr = nullptr;
    bool usingDataset = false;

    if (seriesOpt.contains("data") && seriesOpt["data"].is_array()) {
        dataArr = &seriesOpt["data"];
    } else if (datasetSource && datasetSource->is_array()) {
        dataArr = datasetSource;
        usingDataset = true;
    }
    if (!dataArr) return;

    const Option* encode = (seriesOpt.contains("encode") && seriesOpt["encode"].is_object())
        ? &seriesOpt["encode"] : nullptr;

    // Parse explicit dimensions (series.dimensions or dataset.dimensions)
    auto collectDims = [&](const Option& dimsOpt) {
        if (!dimsOpt.is_array()) return;
        dimNames_.clear();
        for (const auto& d : dimsOpt) {
            if (d.is_string()) dimNames_.push_back(d.get<std::string>());
            else if (d.is_object() && d.contains("name") && d["name"].is_string()) {
                dimNames_.push_back(d["name"].get<std::string>());
            } else {
                dimNames_.push_back("");
            }
        }
    };
    if (seriesOpt.contains("__datasetDimensions")) collectDims(seriesOpt["__datasetDimensions"]);
    if (seriesOpt.contains("dimensions")) collectDims(seriesOpt["dimensions"]);

    const std::string xAxisType = seriesOpt.value("__xAxisType", std::string{});
    const std::string yAxisType = seriesOpt.value("__yAxisType", std::string{});
    const bool xIsCategory = !geoScatter && (xAxisCategories != nullptr || xAxisType == "category");
    const bool yIsCategory = !geoScatter && (yAxisCategories != nullptr || yAxisType == "category");
    auto resolveCatIdxHelper = [](const std::string& s, const Option* cats) -> std::optional<double> {
        if (!cats || !cats->is_array()) return std::nullopt;
        for (std::size_t ci = 0; ci < cats->size(); ++ci) {
            if (jsonScalarToString((*cats)[ci]) == s) return static_cast<double>(ci);
        }
        return std::nullopt;
    };
    auto resolveCoordNum = [&](const Option* field, bool isCat, const Option* cats, int idx, double nanFallback) -> double {
        if (!field) return nanFallback;
        if (isCat) {
            if (field->is_string()) {
                return resolveCatIdxHelper(field->get_ref<const std::string&>(), cats).value_or(static_cast<double>(idx));
            }
            if (auto num = util::tryToNumber(*field)) return *num;
            return static_cast<double>(idx);
        }
        const double v = jsonToDoubleOrNaN(*field);
        if (std::isfinite(v)) return v;
        if (field->is_string()) {
            if (auto ci = resolveCatIdxHelper(field->get_ref<const std::string&>(), cats)) return *ci;
        }
        return nanFallback;
    };

    // Detect or honor explicit dataset sourceHeader (false / true / integer / "auto")
    std::size_t startRow = 0;
    const std::string layoutBy = seriesOpt.value("seriesLayoutBy", std::string("column"));
    const int seriesIdxHint = seriesOpt.value("__seriesIndex", 0);
    if (usingDataset && !dataArr->empty() && (*dataArr)[0].is_array()) {
        bool useAutoHeader = true;
        if (seriesOpt.contains("__datasetSourceHeader")) {
            const auto& sh = seriesOpt["__datasetSourceHeader"];
            if (sh.is_boolean()) {
                useAutoHeader = false;
                if (sh.get<bool>()) {
                    startRow = 1;
                    if (dimNames_.empty()) {
                        for (const auto& cell : (*dataArr)[0]) dimNames_.push_back(jsonScalarToString(cell));
                    }
                }
            } else if (sh.is_number_integer()) {
                useAutoHeader = false;
                const int rows = sh.get<int>();
                startRow = rows > 0 ? static_cast<std::size_t>(rows) : 0;
                if (startRow > 0 && dimNames_.empty()) {
                    for (const auto& cell : (*dataArr)[0]) dimNames_.push_back(jsonScalarToString(cell));
                }
            }
        }
        if (useAutoHeader) {
            bool headerRow = true;
            for (const auto& cell : (*dataArr)[0]) {
                if (!cell.is_string()) { headerRow = false; break; }
            }
            if (headerRow) {
                if (dimNames_.empty()) {
                    for (const auto& cell : (*dataArr)[0]) {
                        dimNames_.push_back(cell.get<std::string>());
                    }
                }
                startRow = 1;
            }
        }
    }

    // Handle seriesLayoutBy: "row" on 2D array dataset (row 0 = categories, row (1+seriesIdx) = values)
    if (usingDataset && !encode && layoutBy == "row" && dataArr->size() > 1 && (*dataArr)[0].is_array()) {
        const auto& header = (*dataArr)[0];
        const std::size_t rowIdx = static_cast<std::size_t>(seriesIdxHint) + 1;
        if (rowIdx < dataArr->size() && (*dataArr)[rowIdx].is_array()) {
            const auto& row = (*dataArr)[rowIdx];
            for (std::size_t c = 1; c < row.size(); ++c) {
                DataItem di;
                di.rawIndex = static_cast<int>(c - 1);
                di.rawItem = row[c];
                const std::string cat = c < header.size() ? jsonScalarToString(header[c]) : std::to_string(c - 1);
                di.name = cat;
                di.id = cat;
                di.values = {static_cast<double>(c - 1), jsonToDoubleOrNaN(row[c])};
                di.scalarDimension = 1;
                di.strValues = {cat, ""};
                items_.push_back(std::move(di));
            }
            return;
        }
    }

    // Auto-encode 2D array dataset by column when no explicit `encode` is provided
    // (ECharts standard: col 0 = category/x, col (1 + seriesIdx) = y; 3D series: [x, y, z, (size)])
    if (usingDataset && !encode && !dataArr->empty() && (*dataArr)[startRow < dataArr->size() ? startRow : 0].is_array()) {
        const bool is3DSeries = (seriesType == "bar3D" || seriesType == "scatter3D" ||
                                 seriesType == "line3D" || seriesType == "surface");
        const std::size_t valCol = static_cast<std::size_t>(seriesIdxHint) + 1;
        for (std::size_t r = startRow; r < dataArr->size(); ++r) {
            const auto& row = (*dataArr)[r];
            if (!row.is_array() || row.empty()) continue;
            const int idx = static_cast<int>(r - startRow);
            DataItem di;
            di.rawIndex = idx;
            di.rawItem = row;
            const std::string xs = jsonScalarToString(row[0]);
            const double xn = resolveCoordNum(&row[0], xIsCategory, xAxisCategories, idx,
                geoScatter ? std::numeric_limits<double>::quiet_NaN() : static_cast<double>(idx));
            di.name = xs;
            di.id = !xs.empty() ? xs : std::to_string(idx);
            if (geoScatter && std::isfinite(xn) && row.size() >= 2) {
                di.values = {xn, jsonToDoubleOrNaN(row[1])};
                if (row.size() >= 3) di.values.push_back(jsonToDoubleOrNaN(row[2]));
            } else if (is3DSeries && row.size() >= 3) {
                const std::string ys = jsonScalarToString(row[1]);
                const double ry = resolveCoordNum(&row[1], yIsCategory, yAxisCategories, idx, static_cast<double>(idx));
                const double zn = jsonToDoubleOrNaN(row[2]);
                di.values = {xn, ry, zn};
                di.strValues = {xs, ys, jsonScalarToString(row[2])};
                if (row.size() >= 4) {
                    di.values.push_back(jsonToDoubleOrNaN(row[3]));
                    di.strValues.push_back(jsonScalarToString(row[3]));
                }
                if (!xs.empty() && !ys.empty()) di.id = xs + "_" + ys + "_" + std::to_string(idx);
            } else {
                const double yn = valCol < row.size() ? jsonToDoubleOrNaN(row[valCol])
                                                      : (row.size() > 1 ? jsonToDoubleOrNaN(row[1]) : std::numeric_limits<double>::quiet_NaN());
                di.values = {xn, yn};
                di.strValues = {xs, ""};
                if (geoScatter && row[0].is_string() && !std::isfinite(xn)) di.scalarDimension = 1;
            }
            items_.push_back(std::move(di));
        }
        return;
    }

    auto resolveFieldFromRow = [&](const Option& row, const Option& fieldSpec) -> const Option* {
        if (row.is_object() && fieldSpec.is_string()) {
            const auto& key = fieldSpec.get_ref<const std::string&>();
            if (row.contains(key)) return &row[key];
        } else if (row.is_array()) {
            if (fieldSpec.is_number_integer()) {
                const int idx = fieldSpec.get<int>();
                if (idx >= 0 && static_cast<std::size_t>(idx) < row.size()) return &row[static_cast<std::size_t>(idx)];
            } else if (fieldSpec.is_string()) {
                const auto& key = fieldSpec.get_ref<const std::string&>();
                for (std::size_t c = 0; c < dimNames_.size(); ++c) {
                    if (dimNames_[c] == key && c < row.size()) return &row[c];
                }
            }
        }
        return nullptr;
    };

    items_.reserve(dataArr->size() - startRow);
    for (std::size_t r = startRow; r < dataArr->size(); ++r) {
        const auto& raw = (*dataArr)[r];
        const int idx = static_cast<int>(r - startRow);
        DataItem di;
        di.rawIndex = idx;
        di.rawItem = raw;

        if ((usingDataset || seriesType == "candlestick" || seriesType == "k" || seriesType == "ohlc") && encode) {
            // Dataset / inline + encode mode (supports x, y, z, array OHLC encode y:[1,2,3,4] or x:[1,2,3,4], value, itemName, itemId, size)
            const Option& rowRef = (raw.is_object() && raw.contains("value") && raw["value"].is_array())
                ? raw["value"] : raw;
            if (encode->contains("itemId")) {
                if (const auto* f = resolveFieldFromRow(rowRef, (*encode)["itemId"])) di.id = jsonScalarToString(*f);
            } else if (raw.is_object() && raw.contains("id")) {
                di.id = jsonScalarToString(raw["id"]);
            }
            if (encode->contains("itemName")) {
                if (const auto* f = resolveFieldFromRow(rowRef, (*encode)["itemName"])) di.name = jsonScalarToString(*f);
            } else if (raw.is_object() && raw.contains("name")) {
                di.name = jsonScalarToString(raw["name"]);
            }

            // Multi-dimensional array encode (e.g. candlestick vertical y:[1,2,3,4] or horizontal x:[1,2,3,4])
            const bool arrayY = encode->contains("y") && (*encode)["y"].is_array() && (*encode)["y"].size() >= 4;
            const bool arrayX = encode->contains("x") && (*encode)["x"].is_array() && (*encode)["x"].size() >= 4;
            if (arrayY || arrayX) {
                const Option& coordSpec = arrayY ? (*encode)["x"] : (*encode)["y"];
                const Option& ohlcSpecs = arrayY ? (*encode)["y"] : (*encode)["x"];
                const Option* cf = resolveFieldFromRow(rowRef, coordSpec);
                const std::string cs = cf ? jsonScalarToString(*cf) : std::string{};
                const double cn = resolveCoordNum(cf, arrayY ? xIsCategory : yIsCategory,
                                                  arrayY ? xAxisCategories : yAxisCategories,
                                                  idx, static_cast<double>(idx));
                di.values.push_back(cn);
                di.strValues.push_back(cs);
                for (const auto& dimSpec : ohlcSpecs) {
                    const Option* vf = resolveFieldFromRow(rowRef, dimSpec);
                    di.values.push_back(vf ? jsonToDoubleOrNaN(*vf) : std::numeric_limits<double>::quiet_NaN());
                    di.strValues.push_back(vf ? jsonScalarToString(*vf) : std::string{});
                }
                if (di.name.empty()) di.name = !cs.empty() ? cs : std::to_string(idx);
                if (di.id.empty()) di.id = di.name;
                items_.push_back(std::move(di));
                continue;
            }

            if (encode->contains("x") && encode->contains("y")) {
                const auto* xf = resolveFieldFromRow(rowRef, (*encode)["x"]);
                const auto* yf = resolveFieldFromRow(rowRef, (*encode)["y"]);
                const std::string xs = xf ? jsonScalarToString(*xf) : std::string{};
                const std::string ys = yf ? jsonScalarToString(*yf) : std::string{};
                const double rx = resolveCoordNum(xf, xIsCategory, xAxisCategories, idx,
                    geoScatter ? std::numeric_limits<double>::quiet_NaN() : static_cast<double>(idx));
                const double ry = resolveCoordNum(yf, yIsCategory, yAxisCategories, idx, std::numeric_limits<double>::quiet_NaN());
                di.values = {rx, ry};
                di.strValues = {xs, ys};
                if (encode->contains("z")) {
                    const auto* zf = resolveFieldFromRow(rowRef, (*encode)["z"]);
                    const std::string zs = zf ? jsonScalarToString(*zf) : std::string{};
                    const double zn = zf ? jsonToDoubleOrNaN(*zf) : std::numeric_limits<double>::quiet_NaN();
                    di.values.push_back(zn);
                    di.strValues.push_back(zs);
                }
                if (di.name.empty()) di.name = !xs.empty() ? xs : ys;
            } else if (encode->contains("value")) {
                const auto* vf = resolveFieldFromRow(rowRef, (*encode)["value"]);
                di.values = {vf ? jsonToDoubleOrNaN(*vf) : std::numeric_limits<double>::quiet_NaN()};
                di.scalarDimension = 0;
            } else if (encode->contains("y")) {
                const auto* yf = resolveFieldFromRow(rowRef, (*encode)["y"]);
                di.values = {static_cast<double>(idx), yf ? jsonToDoubleOrNaN(*yf) : std::numeric_limits<double>::quiet_NaN()};
                di.scalarDimension = 1;
            }
            if (encode->contains("size")) {
                if (const auto* sf = resolveFieldFromRow(rowRef, (*encode)["size"])) {
                    di.values.push_back(jsonToDoubleOrNaN(*sf));
                }
            }
            if (di.id.empty()) {
                if (encode->contains("z") && !di.name.empty()) {
                    di.id = di.name + "_" + std::to_string(idx);
                } else {
                    di.id = !di.name.empty() ? di.name : std::to_string(idx);
                }
            }
            items_.push_back(std::move(di));
            continue;
        }

        // Standard ECharts series.data item shapes:
        // 1. Null / "-" (missing data)
        if (raw.is_null() || (raw.is_string() && raw.get_ref<const std::string&>() == "-")) {
            di.values = {static_cast<double>(idx), std::numeric_limits<double>::quiet_NaN()};
            if (xAxisCategories && xAxisCategories->is_array() && static_cast<std::size_t>(idx) < xAxisCategories->size()) {
                di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(idx)]);
            }
            di.id = !di.name.empty() ? di.name : std::to_string(idx);
            items_.push_back(std::move(di));
            continue;
        }

        // 2. Scalar number (e.g. [120, 200, 150])
        if (raw.is_number()) {
            const double val = raw.get<double>();
            if (seriesType == "pie" || seriesType == "funnel" || seriesType == "gauge") {
                di.values = {val};
            } else {
                di.values = {static_cast<double>(idx), val};
                di.scalarDimension = 1;
            }
            if (xAxisCategories && xAxisCategories->is_array() && static_cast<std::size_t>(idx) < xAxisCategories->size()) {
                di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(idx)]);
                di.strValues = {di.name, ""};
            }
            di.id = !di.name.empty() ? di.name : std::to_string(idx);
            items_.push_back(std::move(di));
            continue;
        }

        // 3. Array tuple (e.g. [x, y], [x, y, val], [open, close, low, high], [min, q1, median, q3, max])
        if (raw.is_array()) {
            const bool isCandle = (seriesType == "candlestick" || seriesType == "k" || seriesType == "ohlc");
            for (std::size_t c = 0; c < raw.size(); ++c) {
                const auto& cell = raw[c];
                di.strValues.push_back(jsonScalarToString(cell));
                double num = jsonToDoubleOrNaN(cell);
                if (c == 0 && xIsCategory && cell.is_string() && (!isCandle || raw.size() >= 5)) {
                    num = resolveCoordNum(&cell, true, xAxisCategories, idx, static_cast<double>(idx));
                } else if (c == 1 && yIsCategory && cell.is_string() && !isCandle) {
                    num = resolveCoordNum(&cell, true, yAxisCategories, idx, static_cast<double>(idx));
                }
                di.values.push_back(num);
            }
            if (geoScatter && raw.size() == 2 && raw[0].is_string() && !std::isfinite(di.values[0]))
                di.scalarDimension = 1;
            if (!di.strValues.empty()) {
                if (isCandle) {
                    // 5-tuple [date/x, open, close, low, high] uses col 0 as name; 4-tuple [o,c,l,h] uses xAxisCategories[idx]
                    if (raw.size() >= 5 && raw[0].is_string()) {
                        di.name = di.strValues[0];
                    } else if (xAxisCategories && xAxisCategories->is_array() &&
                               static_cast<std::size_t>(idx) < xAxisCategories->size()) {
                        di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(idx)]);
                    } else {
                        di.name = std::to_string(idx);
                    }
                } else if (xAxisCategories && xAxisCategories->is_array() &&
                           !di.values.empty() && std::isfinite(di.values[0]) &&
                           static_cast<std::size_t>(di.values[0]) < xAxisCategories->size() &&
                           (seriesType == "heatmap" || seriesType == "boxplot")) {
                    di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(di.values[0])]);
                } else if (xAxisCategories && xAxisCategories->is_array() &&
                           static_cast<std::size_t>(idx) < xAxisCategories->size() &&
                           seriesType == "boxplot") {
                    di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(idx)]);
                } else {
                    di.name = di.strValues[0];
                }
            }
            di.id = !di.name.empty() ? di.name : std::to_string(idx);
            items_.push_back(std::move(di));
            continue;
        }

        // 4. Object item (e.g. {name: "Jan", value: 35, id: "jan", itemStyle: {...}})
        if (raw.is_object()) {
            if (raw.contains("id")) di.id = jsonScalarToString(raw["id"]);
            if (raw.contains("name")) di.name = jsonScalarToString(raw["name"]);
            if (di.name.empty() && xAxisCategories && xAxisCategories->is_array() &&
                static_cast<std::size_t>(idx) < xAxisCategories->size()) {
                di.name = jsonScalarToString((*xAxisCategories)[static_cast<std::size_t>(idx)]);
            }
            if (raw.contains("value")) {
                const auto& val = raw["value"];
                if (val.is_array()) {
                    for (const auto& cell : val) {
                        di.strValues.push_back(jsonScalarToString(cell));
                        di.values.push_back(jsonToDoubleOrNaN(cell));
                    }
                } else if (val.is_number()) {
                    const double v = val.get<double>();
                    if (seriesType == "pie" || seriesType == "funnel" || seriesType == "gauge" || seriesType == "map") {
                        di.values = {v};
                    } else {
                        di.values = {static_cast<double>(idx), v};
                        di.scalarDimension = 1;
                        di.strValues = {di.name, ""};
                    }
                } else {
                    di.values = {jsonToDoubleOrNaN(val)};
                    di.scalarDimension = 0;
                }
            } else if (usingDataset) {
                // Dataset object without explicit encode: take first string as name and first number as value
                std::string firstStr;
                double firstNum = std::numeric_limits<double>::quiet_NaN();
                for (auto it = raw.begin(); it != raw.end(); ++it) {
                    if (it.key() == "id") continue;
                    if (it.value().is_string() && firstStr.empty()) firstStr = it.value().get<std::string>();
                    if (it.value().is_number() && !std::isfinite(firstNum)) firstNum = it.value().get<double>();
                }
                if (di.name.empty()) di.name = firstStr;
                di.values = {static_cast<double>(idx), firstNum};
                di.scalarDimension = 1;
                di.strValues = {di.name, ""};
            }
            if (di.id.empty()) di.id = !di.name.empty() ? di.name : std::to_string(idx);
            items_.push_back(std::move(di));
            continue;
        }
    }
    (void)yAxisCategories;
}

void SeriesData::initFromTyped(const TypedSeriesData& typed) {
    items_.clear();
    appendTyped(typed);
}

void SeriesData::appendTyped(const TypedSeriesData& typed) {
    const std::size_t nRows = typed.rowCount();
    const std::size_t nCols = typed.columns.size();
    if (nRows == 0 || nCols == 0) return;

    const std::size_t baseIdx = items_.size();
    items_.reserve(baseIdx + nRows);

    const bool hasLabels = !typed.labels.empty();
    for (std::size_t r = 0; r < nRows; ++r) {
        DataItem di;
        const std::size_t globalIdx = baseIdx + r;
        di.rawIndex = static_cast<int>(globalIdx);
        if (hasLabels && r < typed.labels.size()) {
            di.name = typed.labels[r];
            di.id = di.name;
        } else {
            di.id = std::to_string(globalIdx);
        }
        if (nCols == 1) {
            di.values = {static_cast<double>(globalIdx), typed.columns[0][r]};
            di.scalarDimension = 1;
            if (!di.name.empty()) di.strValues = {di.name, ""};
        } else {
            di.values.resize(nCols);
            for (std::size_t c = 0; c < nCols; ++c) {
                const auto& col = typed.columns[c];
                di.values[c] = (r < col.size()) ? col[r] : std::numeric_limits<double>::quiet_NaN();
            }
            if (!di.name.empty()) di.strValues.push_back(di.name);
        }
        items_.push_back(std::move(di));
    }
}

Extent SeriesData::getDataExtent(std::size_t dim, bool useStack) const {
    Extent ext;
    for (const auto& it : items_) {
        if (it.filteredOut) continue;
        if (useStack && it.isStacked) {
            ext.include(it.stackBase);
            ext.include(it.stackResult);
        } else if (dim < it.values.size()) {
            ext.include(it.values[dim]);
        }
    }
    return ext;
}

} // namespace gChart
