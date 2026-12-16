#include <gChart/guikits_chart.h>

#include "chart_3d.h"
#include "gChart/core/echarts.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/number.h"
#include "gChart/zrender/animator.h"

#include <charts/ui/chart_frame.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_value_widget.h>
#include <gUIkits/widget_registry.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace gChart::api {
namespace {

using gUIkits::Element;

constexpr std::size_t kMaxRowsBytes = 16 * 1024;
constexpr std::size_t kMaxOptionBytes = 256 * 1024;
constexpr std::size_t kMaxRows = 256;
constexpr std::size_t kMaxColumns = 32;
constexpr float kMinPlotExtent = 180.0f;
constexpr float kDefaultMorphDurationMs = 350.0f;
constexpr float kMaxMorphDurationMs = 5000.0f;

std::string formatClassicNumber(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << value;
    return out.str();
}

bool parseBoolAttr(const std::string* value, bool fallback) {
    if (!value || value->empty()) return fallback;
    if (*value == "true" || *value == "1" || *value == "on" || *value == "yes") return true;
    if (*value == "false" || *value == "0" || *value == "off" || *value == "no") return false;
    return fallback;
}

float parseDurationAttr(const std::string* value, float fallback = kDefaultMorphDurationMs) {
    if (!value || value->empty()) return fallback;
    std::istringstream in(*value);
    in.imbue(std::locale::classic());
    float ms = fallback;
    if (in >> ms && (in >> std::ws).eof() && std::isfinite(ms)) {
        return std::clamp(ms, 0.0f, kMaxMorphDurationMs);
    }
    return fallback;
}

bool parseMode3DAttr(const std::string* value, bool fallback) {
    if (!value || value->empty()) return fallback;
    std::string lower;
    for (unsigned char ch : *value) lower.push_back(static_cast<char>(std::tolower(ch)));
    if (lower == "3d" || lower == "true" || lower == "1") return true;
    if (lower == "2d" || lower == "false" || lower == "0") return false;
    return fallback;
}

float parseAngleAttr(const std::string* value, float fallback, float minV, float maxV) {
    if (!value || value->empty()) return fallback;
    std::istringstream in(*value);
    in.imbue(std::locale::classic());
    float parsed = fallback;
    if (in >> parsed && (in >> std::ws).eof() && std::isfinite(parsed)) {
        return std::clamp(parsed, minV, maxV);
    }
    return fallback;
}

// Validate flat JSON row array payload (used by Toad data-chart-rows / chart.data/1)
Option parseAndValidateRows(std::string_view payload) {
    if (payload.size() > kMaxRowsBytes) {
        throw std::invalid_argument("Chart data exceeds the input byte limit");
    }
    const auto rows = Option::parse(payload.begin(), payload.end(), [](int depth, auto, auto&) {
        if (depth > 3) throw std::invalid_argument("Chart rows must contain scalar values");
        return true;
    });
    if (!rows.is_array() || rows.size() > kMaxRows) {
        throw std::invalid_argument("Chart data must be an array of at most 256 rows");
    }
    std::map<std::string, Option::value_t> schema;
    std::unordered_set<std::string> ids;
    for (const auto& row : rows) {
        if (!row.is_object() || row.empty() || row.size() > kMaxColumns ||
            (!schema.empty() && row.size() != schema.size())) {
            throw std::invalid_argument("Chart rows must have the same non-empty fields");
        }
        const bool first = schema.empty();
        for (auto it = row.begin(); it != row.end(); ++it) {
            const auto& v = it.value();
            if (it.key().empty()) throw std::invalid_argument("Chart field name cannot be empty");
            Option::value_t normType = v.type();
            if (v.is_number()) {
                const double n = v.get<double>();
                if (!std::isfinite(n) || std::abs(n) > (std::numeric_limits<float>::max)()) {
                    throw std::invalid_argument("Chart numbers must fit finite float range");
                }
                normType = Option::value_t::number_float;
            } else if (!v.is_string() && !v.is_boolean()) {
                throw std::invalid_argument("Chart fields must be finite numbers, strings or booleans");
            }
            if (first) {
                schema.emplace(it.key(), normType);
            } else {
                auto dec = schema.find(it.key());
                if (dec == schema.end() || dec->second != normType) {
                    throw std::invalid_argument("Chart rows must agree on field names and types");
                }
            }
            if (it.key() == "id") {
                const std::string id = v.is_string() ? v.get<std::string>() : v.dump();
                if (id.empty() || !ids.emplace(id).second) {
                    throw std::invalid_argument("Chart row IDs must be non-empty and unique");
                }
            }
        }
    }
    return rows;
}

// Apply a validated flat row array into an ECharts Option (updates dataset[0].source or series data)
Option applyRowsToOption(const Option& baseOpt, const Option& rows) {
    Option out = baseOpt;
    if (!rows.is_array()) return out;

    // 1. If option uses dataset, replace dataset[0].source directly!
    if (out.contains("dataset")) {
        if (out["dataset"].is_array() && !out["dataset"].empty() && out["dataset"][0].is_object()) {
            out["dataset"][0]["source"] = rows;
            return out;
        }
        if (out["dataset"].is_object()) {
            out["dataset"]["source"] = rows;
            return out;
        }
    }

    // 2. Otherwise map rows intelligently into series / xAxis / radar based on chart type
    if (!out.contains("series")) return out;
    Option& seriesField = out["series"];
    Option* firstSeries = seriesField.is_array() && !seriesField.empty()
        ? &seriesField[0]
        : (seriesField.is_object() ? &seriesField : nullptr);
    if (!firstSeries || !firstSeries->is_object()) return out;

    const std::string sType = firstSeries->value("type", std::string("bar"));

    auto getStr = [](const Option& row, const std::initializer_list<const char*>& keys) -> std::string {
        for (const char* k : keys) {
            if (row.contains(k)) {
                if (row[k].is_string()) return row[k].get<std::string>();
                if (row[k].is_number()) return formatClassicNumber(row[k].get<double>());
            }
        }
        return {};
    };
    auto getNum = [](const Option& row, const std::initializer_list<const char*>& keys) -> std::optional<double> {
        for (const char* k : keys) {
            if (row.contains(k)) {
                if (auto n = util::tryToNumber(row[k])) return n;
            }
        }
        // Fallback: first numeric field
        for (auto it = row.begin(); it != row.end(); ++it) {
            if (it.key() == "id") continue;
            if (auto n = util::tryToNumber(it.value())) return n;
        }
        return std::nullopt;
    };

    if (sType == "pie" || sType == "funnel" || sType == "map") {
        Option newData = Option::array();
        for (const auto& row : rows) {
            Option item = Option::object();
            const std::string nm = getStr(row, {"name", "group", "category", "region", "label", "month"});
            const std::string id = row.contains("id") ? getStr(row, {"id"}) : nm;
            item["id"] = id;
            item["name"] = nm;
            item["value"] = getNum(row, {"value", "revenue", "score", "amount"}).value_or(0.0);
            if (row.contains("geometry")) item["geometry"] = row["geometry"];
            newData.push_back(std::move(item));
        }
        (*firstSeries)["data"] = std::move(newData);
        return out;
    }

    if (sType == "radar") {
        Option vals = Option::array();
        Option inds = Option::array();
        for (const auto& row : rows) {
            const std::string nm = getStr(row, {"metric", "name", "category"});
            const double v = getNum(row, {"score", "value"}).value_or(0.0);
            vals.push_back(v);
            inds.push_back(Option{{"name", nm}, {"max", 100}});
        }
        if (out.contains("radar") && out["radar"].is_object()) {
            out["radar"]["indicator"] = std::move(inds);
        }
        (*firstSeries)["data"] = Option::array({Option{{"name", firstSeries->value("name", "Score")}, {"value", std::move(vals)}}});
        return out;
    }

    if (sType == "boxplot") {
        Option cats = Option::array();
        Option data = Option::array();
        for (const auto& row : rows) {
            const std::string g = getStr(row, {"group", "name", "category"});
            cats.push_back(g);
            data.push_back(Option{
                {"id", row.contains("id") ? getStr(row, {"id"}) : g},
                {"name", g},
                {"value", Option::array({
                    getNum(row, {"lo", "min"}).value_or(0.0),
                    getNum(row, {"q1"}).value_or(0.0),
                    getNum(row, {"mid", "median"}).value_or(0.0),
                    getNum(row, {"q3"}).value_or(0.0),
                    getNum(row, {"hi", "max"}).value_or(0.0)
                })}
            });
        }
        if (out.contains("xAxis") && out["xAxis"].is_object()) out["xAxis"]["data"] = std::move(cats);
        (*firstSeries)["data"] = std::move(data);
        return out;
    }

    if (sType == "heatmap") {
        std::vector<std::string> xCats, yCats;
        auto idxOf = [](std::vector<std::string>& vec, const std::string& s) {
            auto it = std::find(vec.begin(), vec.end(), s);
            if (it != vec.end()) return static_cast<int>(it - vec.begin());
            vec.push_back(s);
            return static_cast<int>(vec.size() - 1);
        };
        Option data = Option::array();
        for (const auto& row : rows) {
            const std::string xs = getStr(row, {"day", "x", "category"});
            const std::string ys = getStr(row, {"hour", "y", "row"});
            const double val = getNum(row, {"load", "value"}).value_or(0.0);
            const int xi = idxOf(xCats, xs);
            const int yi = idxOf(yCats, ys);
            data.push_back(Option{
                {"id", row.contains("id") ? getStr(row, {"id"}) : (xs + "-" + ys)},
                {"name", xs + " " + ys},
                {"value", Option::array({xi, yi, val})}
            });
        }
        if (out.contains("xAxis") && out["xAxis"].is_object()) out["xAxis"]["data"] = xCats;
        if (out.contains("yAxis") && out["yAxis"].is_object()) out["yAxis"]["data"] = yCats;
        (*firstSeries)["data"] = std::move(data);
        return out;
    }

    if (sType == "scatter" || sType == "effectScatter") {
        // Check if grouped by series/station
        std::map<std::string, Option> bySeries;
        std::vector<std::string> order;
        for (const auto& row : rows) {
            const std::string sKey = getStr(row, {"station", "series", "plan", "group"});
            if (bySeries.find(sKey) == bySeries.end()) {
                bySeries[sKey] = Option::array();
                order.push_back(sKey);
            }
            const double xv = getNum(row, {"temperature", "x"}).value_or(0.0);
            const double yv = getNum(row, {"output", "value", "y"}).value_or(0.0);
            Option item{
                {"id", row.contains("id") ? getStr(row, {"id"}) : (sKey.empty() ? formatClassicNumber(xv) : sKey)},
                {"name", getStr(row, {"name", "month", "profile", "note"})},
                {"value", Option::array({xv, yv})}
            };
            if (row.contains("asset")) item["image"] = row["asset"];
            if (row.contains("note")) item["labelText"] = row["note"];
            bySeries[sKey].push_back(std::move(item));
        }
        if (order.size() > 1) {
            Option newSeries = Option::array();
            for (const auto& sKey : order) {
                Option sCopy = *firstSeries;
                sCopy["name"] = sKey;
                sCopy["data"] = std::move(bySeries[sKey]);
                newSeries.push_back(std::move(sCopy));
            }
            out["series"] = std::move(newSeries);
            return out;
        }
    }

    // Cartesian bar / line / custom: check if rows have a categorical `series` / `plan` field
    std::vector<std::string> xCats;
    std::unordered_map<std::string, int> xCatIndex;
    std::vector<std::string> seriesOrder;
    std::unordered_map<std::string, std::size_t> seriesIndexMap;

    for (const auto& row : rows) {
        const std::string xLbl = getStr(row, {"month", "x", "category", "profile", "group", "day", "name"});
        if (!xLbl.empty() && xCatIndex.find(xLbl) == xCatIndex.end()) {
            xCatIndex[xLbl] = static_cast<int>(xCats.size());
            xCats.push_back(xLbl);
        }
        const std::string sLbl = getStr(row, {"series", "plan"});
        if (!sLbl.empty() && seriesIndexMap.find(sLbl) == seriesIndexMap.end()) {
            seriesIndexMap[sLbl] = seriesOrder.size();
            seriesOrder.push_back(sLbl);
        }
    }

    if (out.contains("xAxis")) {
        if (out["xAxis"].is_object()) out["xAxis"]["data"] = xCats;
        else if (out["xAxis"].is_array() && !out["xAxis"].empty() && out["xAxis"][0].is_object()) {
            out["xAxis"][0]["data"] = xCats;
        }
    }

    if (!seriesOrder.empty()) {
        Option newSeries = Option::array();
        for (const auto& sName : seriesOrder) {
            Option sCopy = *firstSeries;
            sCopy["name"] = sName;
            Option sData = Option::array();
            for (const auto& row : rows) {
                const std::string rowSeries = getStr(row, {"series", "plan"});
                if (rowSeries != sName) continue;
                const std::string xLbl = getStr(row, {"month", "x", "category", "name"});
                const int xi = xCatIndex.count(xLbl) ? xCatIndex[xLbl] : static_cast<int>(sData.size());
                const double yv = getNum(row, {"revenue", "value", "y", "amount"}).value_or(0.0);
                sData.push_back(Option{
                    {"id", row.contains("id") ? getStr(row, {"id"}) : xLbl},
                    {"name", xLbl},
                    {"value", Option::array({xi, yv})}
                });
            }
            sCopy["data"] = std::move(sData);
            newSeries.push_back(std::move(sCopy));
        }
        out["series"] = std::move(newSeries);
        return out;
    }

    // Single series update (handles bar, line, custom errorbar/errorband/trail/tick/rule, scatter image/text)
    Option newData = Option::array();
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const std::string xLbl = getStr(row, {"month", "x", "category", "profile", "group", "name"});
        const std::string id = row.contains("id") ? getStr(row, {"id"}) : (!xLbl.empty() ? xLbl : std::to_string(i));
        const double yv = getNum(row, {"value", "revenue", "y", "score"}).value_or(0.0);
        Option item = Option::object();
        item["id"] = id;
        item["name"] = xLbl;

        if (sType == "custom") {
            const std::string shape = firstSeries->value("renderShape", std::string("errorbar"));
            if (shape == "errorbar" || shape == "errorband") {
                const double sp = getNum(row, {"spread"}).value_or(0.0);
                item["value"] = Option::array({static_cast<double>(i), yv, yv - sp, yv + sp});
            } else if (shape == "trail") {
                const double sz = getNum(row, {"size"}).value_or(6.0);
                item["value"] = Option::array({static_cast<double>(i), yv, sz});
            } else {
                item["value"] = Option::array({static_cast<double>(i), yv});
            }
        } else {
            item["value"] = Option::array({static_cast<double>(i), yv});
        }
        if (row.contains("asset")) item["image"] = row["asset"];
        if (row.contains("note")) item["labelText"] = row["note"];
        newData.push_back(std::move(item));
    }
    (*firstSeries)["data"] = std::move(newData);
    return out;
}

// Extract flat row snapshot from an ECharts Option so initial morph transitions smoothly
Option extractInitialRows(const Option& opt) {
    if (opt.contains("dataset")) {
        if (opt["dataset"].is_array() && !opt["dataset"].empty() &&
            opt["dataset"][0].is_object() && opt["dataset"][0].contains("source") &&
            opt["dataset"][0]["source"].is_array()) {
            return opt["dataset"][0]["source"];
        }
        if (opt["dataset"].is_object() && opt["dataset"].contains("source") &&
            opt["dataset"]["source"].is_array()) {
            return opt["dataset"]["source"];
        }
    }
    Option rows = Option::array();
    if (!opt.contains("series")) return rows;
    Option seriesArr = opt["series"].is_array() ? opt["series"] : Option::array({opt["series"]});
    for (const auto& s : seriesArr) {
        if (!s.is_object() || !s.contains("data") || !s["data"].is_array()) continue;
        const std::string sName = s.value("name", std::string{});
        const auto& dataArr = s["data"];
        for (std::size_t i = 0; i < dataArr.size(); ++i) {
            const auto& item = dataArr[i];
            Option row = Option::object();
            if (item.is_object()) {
                if (item.contains("id")) row["id"] = item["id"];
                if (item.contains("name")) row["name"] = item["name"];
                if (!sName.empty()) row["series"] = sName;
                if (item.contains("value")) {
                    const auto& v = item["value"];
                    if (v.is_number()) row["value"] = v.get<double>();
                    else if (v.is_array() && !v.empty() && v.back().is_number()) {
                        row["value"] = v.back().get<double>();
                    }
                }
            } else if (item.is_number()) {
                row["id"] = std::to_string(i);
                if (!sName.empty()) row["series"] = sName;
                row["value"] = item.get<double>();
            }
            if (!row.empty()) rows.push_back(std::move(row));
        }
    }
    return rows;
}

// Interpolate numeric fields between two flat row arrays for smooth ECharts morphing
Option interpolateRows(const Option& fromRows, const Option& toRows, float t) {
    if (!toRows.is_array()) return toRows;

    auto rowKey = [](const Option& row, std::size_t idx) -> std::string {
        if (!row.is_object()) return std::to_string(idx);
        if (row.contains("id")) return "id:" + row["id"].dump();
        std::string key;
        for (auto it = row.begin(); it != row.end(); ++it) {
            if (it.value().is_string()) {
                key += it.key() + "=" + it.value().get<std::string>() + "|";
            }
        }
        return key.empty() ? ("idx:" + std::to_string(idx)) : key;
    };

    std::unordered_map<std::string, const Option*> fromMap;
    if (fromRows.is_array()) {
        for (std::size_t i = 0; i < fromRows.size(); ++i) {
            fromMap.emplace(rowKey(fromRows[i], i), &fromRows[i]);
        }
    }

    Option blended = Option::array();
    for (std::size_t i = 0; i < toRows.size(); ++i) {
        const auto& tr = toRows[i];
        if (!tr.is_object()) { blended.push_back(tr); continue; }
        auto it = fromMap.find(rowKey(tr, i));
        const Option* fr = (it != fromMap.end()) ? it->second : nullptr;
        Option outRow = tr;
        for (auto fit = tr.begin(); fit != tr.end(); ++fit) {
            if (fit.value().is_number()) {
                const double toV = fit.value().get<double>();
                double fromV = 0.0;
                if (fr) {
                    if (fr->contains(fit.key()) && (*fr)[fit.key()].is_number()) {
                        fromV = (*fr)[fit.key()].get<double>();
                    } else if (fr->contains("value") && (*fr)["value"].is_number()) {
                        fromV = (*fr)["value"].get<double>();
                    }
                }
                outRow[fit.key()] = fromV + (toV - fromV) * static_cast<double>(t);
            }
        }
        blended.push_back(std::move(outRow));
    }
    return blended;
}

class EChartsPlotWidget final : public gUIkits::Widget, public gUIkits::TextValueWidget {
public:
    EChartsPlotWidget(Option baseOption, float width, float height, bool standalone,
                      bool animateDefault = false,
                      float durationDefaultMs = kDefaultMorphDurationMs,
                      bool mode3DDefault = false,
                      std::string themeDefault = "default",
                      std::string groupDefault = "")
        : baseOption_(std::move(baseOption)),
          activeOption_(baseOption_),
          viewWidth_(width),
          viewHeight_(height),
          width_((std::max)(width, kMinPlotExtent)),
          height_((std::max)(height, kMinPlotExtent)),
          standalone_(standalone),
          animateDefault_(animateDefault),
          durationDefaultMs_(std::clamp(durationDefaultMs, 0.0f, kMaxMorphDurationMs)),
          mode3DDefault_(mode3DDefault),
          is3D_(mode3DDefault),
          themeName_(themeDefault.empty() ? "default" : std::move(themeDefault)),
          groupName_(std::move(groupDefault)),
          echarts_(width_, height_, themeName_) {
        RenderOptions ro;
        ro.showTitle = standalone_;
        ro.showLegend = standalone_;
        ro.animate = animateDefault_;
        ro.animationDurationMs = durationDefaultMs_;
        echarts_.setRenderOptions(ro);
        if (!groupName_.empty()) {
            echarts_.setGroup(groupName_);
            gChart::connect(groupName_);
        }
        if (activeOption_.is_object() && !activeOption_.empty()) {
            echarts_.setOption(activeOption_, true);
        }
        currentRows_ = extractInitialRows(baseOption_);
    }

    const std::string& text_value() const override { return boundRows_; }

    void set_text_value(const std::string& value) override {
        if (boundRows_ == value) return;
        boundRows_ = value;
        if (value.empty()) {
            clear_host_attribute("data-chart-rows");
            return;
        }
        // Detect leading non-whitespace character to distinguish row arrays (`[...]`)
        // from JS-style ECharts option / command objects (`{...}`).
        const auto firstNonWs = value.find_first_not_of(" \t\r\n");
        if (firstNonWs != std::string::npos && value[firstNonWs] == '{') {
            try {
                if (value.size() > kMaxOptionBytes || value.find('\0') != std::string::npos) {
                    set_host_attribute("data-chart-error", "Invalid chart command payload");
                    return;
                }
                const Option obj = Option::parse(value);
                if (!obj.is_object()) {
                    set_host_attribute("data-chart-rows", value);
                    return;
                }
                const bool isCommandEnvelope =
                    obj.contains("action") || obj.contains("actions") ||
                    obj.contains("append") || obj.contains("clear") ||
                    obj.contains("theme") || obj.contains("group") ||
                    obj.contains("rows") || obj.contains("option");
                if (isCommandEnvelope) {
                    if (obj.contains("theme") && obj["theme"].is_string()) {
                        set_host_attribute("data-chart-theme", obj["theme"].get<std::string>());
                    }
                    if (obj.contains("group") && obj["group"].is_string()) {
                        set_host_attribute("data-chart-group", obj["group"].get<std::string>());
                    }
                    if (obj.contains("clear")) {
                        if ((obj["clear"].is_boolean() && obj["clear"].get<bool>()) ||
                            (obj["clear"].is_string() && !obj["clear"].get<std::string>().empty())) {
                            set_host_attribute("data-chart-clear", value);
                        }
                    }
                    if (obj.contains("option") && obj["option"].is_object()) {
                        set_host_attribute("data-chart-option", value);
                    }
                    if (obj.contains("rows") && obj["rows"].is_array()) {
                        set_host_attribute("data-chart-rows", obj["rows"].dump());
                    }
                    if (obj.contains("append") && obj["append"].is_object()) {
                        Option ap = obj["append"];
                        if (obj.contains("seq") && !ap.contains("seq")) ap["seq"] = obj["seq"];
                        set_host_attribute("data-chart-append", ap.dump());
                    }
                    if (obj.contains("action") && (obj["action"].is_object() || obj["action"].is_array())) {
                        Option act = obj["action"];
                        if (act.is_object() && obj.contains("seq") && !act.contains("seq")) act["seq"] = obj["seq"];
                        set_host_attribute("data-chart-action", act.dump());
                    } else if (obj.contains("actions") && obj["actions"].is_array()) {
                        set_host_attribute("data-chart-action", obj["actions"].dump());
                    }
                } else {
                    // Plain ECharts option object (`{ "xAxis": ..., "series": [...] }`)
                    set_host_attribute("data-chart-option", value);
                }
                return;
            } catch (...) {
                // Forward malformed JSON to `data-chart-option` so refresh() publishes `data-chart-error`.
                set_host_attribute("data-chart-option", value);
                return;
            }
        }
        set_host_attribute("data-chart-rows", value);
    }

    gUIkits::TextValueObserverId add_edit_observer(EditObserver) override { return 0; }
    bool remove_edit_observer(gUIkits::TextValueObserverId) override { return false; }

    const std::vector<LegendItemInfo>& legendItems() { return echarts_.legendItems(); }

    const char* type_name() const override { return "ChartPlotWidget"; }

    bool needs_frame_update(const Element&) const override {
        return morph_.has_value() || echarts_.needsFrameUpdate();
    }

    void update(float deltaMs, Element& element) override {
        if (!std::isfinite(deltaMs) || deltaMs <= 0.0f) return;
        if (morph_.has_value()) {
            auto& m = *morph_;
            m.elapsedMs += deltaMs;
            const float rawT = m.durationMs > 0.0f
                ? std::clamp(m.elapsedMs / m.durationMs, 0.0f, 1.0f)
                : 1.0f;
            const float easedT = zr::evaluateEasing(m.easing, rawT);
            RenderOptions ro = echarts_.renderOptions();
            ro.animate = false;
            echarts_.setRenderOptions(ro);
            if (rawT >= 1.0f) {
                currentRows_ = m.toRows;
                activeOption_ = applyRowsToOption(baseOption_, currentRows_);
                echarts_.setOption(activeOption_, true);
                morph_.reset();
            } else {
                currentRows_ = interpolateRows(m.fromRows, m.toRows, easedT);
                activeOption_ = applyRowsToOption(baseOption_, currentRows_);
                echarts_.setOption(activeOption_, true);
            }
            hits3D_.clear();
            element.mark_paint_dirty();
            return;
        }
        if (echarts_.needsFrameUpdate()) {
            echarts_.update(deltaMs);
            element.mark_paint_dirty();
        }
    }

    bool handle_event(const gUIkits::Event& event, Element& element) override {
        const float lx = event.x - element.absolute_x();
        const float ly = event.y - element.absolute_y();

        if (is3D_ && !echarts_.globalModel().has3DScene()) {
            if (event.type == gUIkits::EventType::MouseDown) {
                draggingOrbit_ = true;
                dragMoved_ = false;
                dragLastX_ = event.x;
                dragLastY_ = event.y;
                return false;
            }
            if (event.type == gUIkits::EventType::MouseUp) {
                const bool wasDrag = draggingOrbit_ && dragMoved_;
                draggingOrbit_ = false;
                dragMoved_ = false;
                return wasDrag;
            }
            if (event.type == gUIkits::EventType::MouseMove && draggingOrbit_) {
                const float dx = event.x - dragLastX_;
                const float dy = event.y - dragLastY_;
                if (std::hypot(dx, dy) > 1.5f) {
                    dragMoved_ = true;
                    yawDeg_ = std::clamp(yawDeg_ + dx * 0.45f, -85.0f, 85.0f);
                    pitchDeg_ = std::clamp(pitchDeg_ + dy * 0.35f, 8.0f, 72.0f);
                    dragLastX_ = event.x;
                    dragLastY_ = event.y;
                    hits3D_.clear();
                    set_host_attribute("data-chart-yaw", formatClassicNumber(std::round(yawDeg_ * 10.0f) / 10.0f));
                    set_host_attribute("data-chart-pitch", formatClassicNumber(std::round(pitchDeg_ * 10.0f) / 10.0f));
                    element.mark_paint_dirty();
                }
                return true;
            }
        }

        if (event.type == gUIkits::EventType::MouseDown) {
            lastClickedDatum_.reset();
            if (echarts_.handlePointerDown(lx, ly)) {
                element.mark_paint_dirty();
                return true;
            }
            return false;
        }
        if (event.type == gUIkits::EventType::MouseUp) {
            const auto clickedDatum = hitTest(element, event.x, event.y);
            const bool consumed = echarts_.handlePointerUp(lx, ly);
            if (consumed) {
                element.mark_paint_dirty();
            }
            if (clickedDatum) {
                lastClickedDatum_ = CachedClick{event.x, event.y, *clickedDatum};
                return false;
            }
            lastClickedDatum_.reset();
            return consumed;
        }
        if (event.type == gUIkits::EventType::MouseMove) {
            lastClickedDatum_.reset();
            if (is3D_) {
                const auto hit = hitTest(element, event.x, event.y);
                hovered3D_ = hit;
                publishHoverAttributes(hit);
                element.mark_paint_dirty();
                return false;
            }
            const bool dirty = echarts_.handlePointerMove(lx, ly);
            const auto& h = echarts_.hovered();
            if (h) {
                publishHoverAttributes(gUIkits::UiActivatedItem{h->id, h->seriesName, h->value});
            } else {
                publishHoverAttributes(std::nullopt);
            }
            if (dirty) element.mark_paint_dirty();
            return false;
        }
        if (event.type == gUIkits::EventType::MouseLeave) {
            draggingOrbit_ = false;
            dragMoved_ = false;
            hovered3D_.reset();
            publishHoverAttributes(std::nullopt);
            if (echarts_.handlePointerLeave()) element.mark_paint_dirty();
            return false;
        }
        if (event.type == gUIkits::EventType::MouseWheel && !is3D_) {
            if (echarts_.handleWheel(lx, ly, event.delta_y)) {
                element.mark_paint_dirty();
                return true;
            }
        }
        return false;
    }

    bool measure_intrinsic_size(const Element&, float, float, float& width, float& height) const override {
        width = viewWidth_;
        height = viewHeight_;
        return true;
    }

    void emit_render_commands(const Element& element, gUIkits::RenderCommandList& commands) override {
        refresh(element, /*allowHostMutations=*/false);
        commands.save();
        commands.clip_rect(0.0f, 0.0f, element.width(), element.height());

        if (is3D_ && !echarts_.globalModel().has3DScene()) {
            Chart3DRenderOptions view3d;
            view3d.yaw_deg = yawDeg_;
            view3d.pitch_deg = pitchDeg_;
            view3d.selected_id = element.attribute("data-chart-selection");
            view3d.selected_series = element.attribute("data-chart-selection-series");
            view3d.hovered = hovered3D_.has_value() ? &(*hovered3D_) : nullptr;
            (void)echarts_.legendItems(); // ensure model prepared
            render_chart_3d(echarts_.globalModel(), element.width(), element.height(),
                            view3d, commands, hits3D_);
            commands.restore();
            return;
        }

        echarts_.paint(commands);
        commands.restore();
    }

    std::optional<gUIkits::UiActivatedItem> activated_item(
        const Element& element, const gUIkits::Event& event) const override {
        if (lastClickedDatum_ &&
            std::abs(lastClickedDatum_->x - event.x) < 0.5f &&
            std::abs(lastClickedDatum_->y - event.y) < 0.5f) {
            auto item = lastClickedDatum_->item;
            lastClickedDatum_.reset();
            return item;
        }
        return hitTest(element, event.x, event.y);
    }

    void sync_host_semantics_for_layout(Element& element) override {
        refresh(element, /*allowHostMutations=*/true);
    }

private:
    struct CachedClick {
        float x = 0.0f;
        float y = 0.0f;
        gUIkits::UiActivatedItem item;
    };
    mutable std::optional<CachedClick> lastClickedDatum_;

    struct MorphState {
        Option fromRows;
        Option toRows;
        float elapsedMs = 0.0f;
        float durationMs = kDefaultMorphDurationMs;
        std::string easing = "cubicOut";
    };

    void publishHoverAttributes(const std::optional<gUIkits::UiActivatedItem>& hit) {
        if (hit) {
            set_host_attribute("data-chart-hover", hit->id);
            if (!hit->series.empty()) set_host_attribute("data-chart-hover-series", hit->series);
            else clear_host_attribute("data-chart-hover-series");
            set_host_attribute("data-chart-hover-value", formatClassicNumber(hit->value));
        } else {
            clear_host_attribute("data-chart-hover");
            clear_host_attribute("data-chart-hover-series");
            clear_host_attribute("data-chart-hover-value");
        }
    }

    std::optional<gUIkits::UiActivatedItem> hitTest(const Element& element, float absX, float absY) const {
        const float lx = absX - element.absolute_x();
        const float ly = absY - element.absolute_y();
        if (is3D_ && !echarts_.globalModel().has3DScene()) {
            if (hits3D_.empty() && element.width() > 0.0f && element.height() > 0.0f) {
                gUIkits::RenderCommandList scratch(stun::graphics::RendererCapabilities{});
                Chart3DRenderOptions view3d;
                view3d.yaw_deg = yawDeg_;
                view3d.pitch_deg = pitchDeg_;
                (void)echarts_.legendItems();
                render_chart_3d(echarts_.globalModel(), element.width(), element.height(),
                                view3d, scratch, hits3D_);
            }
            return hit_test_chart_3d(hits3D_, lx, ly);
        }
        const auto hit = echarts_.hitTest(lx, ly);
        if (!hit) return std::nullopt;
        return gUIkits::UiActivatedItem{hit->id, hit->seriesName, hit->value};
    }

    void refresh(const Element& element, bool allowHostMutations) {
        if (element.width() <= 0.0f || element.height() <= 0.0f) return;

        // 1. 3D mode & camera attributes
        const bool next3D = parseMode3DAttr(element.attribute("data-chart-mode"), mode3DDefault_);
        if (next3D != is3D_) {
            is3D_ = next3D;
            draggingOrbit_ = false;
            dragMoved_ = false;
            hits3D_.clear();
        }
        if (!draggingOrbit_) {
            if (const auto* yawAttr = element.attribute("data-chart-yaw")) {
                const float ny = parseAngleAttr(yawAttr, yawDeg_, -85.0f, 85.0f);
                if (ny != yawDeg_) { yawDeg_ = ny; hits3D_.clear(); }
            }
            if (const auto* pitchAttr = element.attribute("data-chart-pitch")) {
                const float np = parseAngleAttr(pitchAttr, pitchDeg_, 8.0f, 72.0f);
                if (np != pitchDeg_) { pitchDeg_ = np; hits3D_.clear(); }
            }
        }

        // 2. Selection attributes
        if (const auto* selId = element.attribute("data-chart-selection"); selId && !selId->empty()) {
            const auto* selSer = element.attribute("data-chart-selection-series");
            echarts_.setSelection(SelectionInfo{*selId, selSer ? *selSer : std::string{}});
        } else {
            echarts_.setSelection(std::nullopt);
        }

        // 3. Resize
        const float w = (std::max)(element.width(), kMinPlotExtent);
        const float h = (std::max)(element.height(), kMinPlotExtent);
        if (std::abs(w - width_) > 0.01f || std::abs(h - height_) > 0.01f) {
            width_ = w;
            height_ = h;
            echarts_.resize(width_, height_);
            hits3D_.clear();
        }

        // 3b. Dynamic ECharts theme (`data-chart-theme`) and connect group (`data-chart-group`)
        if (const auto* themeAttr = element.attribute("data-chart-theme")) {
            const std::string nextTheme = themeAttr->empty() ? std::string("default") : *themeAttr;
            if (nextTheme != themeName_) {
                themeName_ = nextTheme;
                echarts_.setThemeName(themeName_);
                if (themeName_ != "default") {
                    echarts_.setThemeOverrides(ThemeOverrides{});
                } else {
                    ThemeOverrides ov;
                    ov.accent = accentColor_;
                    ov.axisColor = axisColor_;
                    ov.textColor = titleColor_;
                    ov.fontFamily = fontFamily_;
                    echarts_.setThemeOverrides(ov);
                }
                hits3D_.clear();
            }
        }
        if (const auto* groupAttr = element.attribute("data-chart-group")) {
            if (*groupAttr != groupName_) {
                groupName_ = *groupAttr;
                echarts_.setGroup(groupName_);
                if (!groupName_.empty()) {
                    gChart::connect(groupName_);
                }
            }
        }

        // 4. CSS variables -> ECharts theme sync (when using the default theme)
        zr::Color nextAccent = accentColor_;
        zr::Color nextAxis = axisColor_;
        zr::Color nextTitle = titleColor_;
        std::string nextFont = fontFamily_;
        if (const auto* style = element.computed_style) {
            nextAccent = style->get_variable_color(stun::graphics::Symbol("--chart-accent"),
                                                   zr::Color(0.314f, 0.439f, 0.867f, 1.0f));
            nextAxis = style->get_variable_color(stun::graphics::Symbol("--chart-axis-color"),
                                                 zr::Color(0.329f, 0.333f, 0.353f, 1.0f));
            nextTitle = style->text_color;
            if (!style->font_family.empty()) nextFont = style->font_family;
        }
        if (nextAccent != accentColor_ || nextAxis != axisColor_ ||
            nextTitle != titleColor_ || nextFont != fontFamily_) {
            accentColor_ = nextAccent;
            axisColor_ = nextAxis;
            titleColor_ = nextTitle;
            fontFamily_ = nextFont;

            if (themeName_ == "default") {
                ThemeOverrides ov;
                ov.accent = accentColor_;
                ov.axisColor = axisColor_;
                ov.textColor = titleColor_;
                ov.fontFamily = fontFamily_;
                echarts_.setThemeOverrides(ov);
                hits3D_.clear();
            }
        }

        // 4b. JS-like `clear()` via `data-chart-clear`
        if (const auto* clearAttr = element.attribute("data-chart-clear");
            clearAttr && !clearAttr->empty() && *clearAttr != attemptedClear_) {
            attemptedClear_ = *clearAttr;
            morph_.reset();
            baseOption_ = Option::object();
            activeOption_ = Option::object();
            currentRows_ = Option::array();
            echarts_.clear();
            hits3D_.clear();
            if (allowHostMutations) clear_host_attribute("data-chart-error");
        }

        // 4c. JS-like `setOption(option, notMerge)` via `data-chart-option`
        const bool animEnabled = parseBoolAttr(element.attribute("data-chart-animate"), animateDefault_);
        const float morphMs = element.attribute("data-chart-duration")
            ? parseDurationAttr(element.attribute("data-chart-duration"), durationDefaultMs_)
            : durationDefaultMs_;
        const std::string easing = element.attribute("data-chart-easing")
            ? *element.attribute("data-chart-easing")
            : std::string("cubicOut");

        if (const auto* optAttr = element.attribute("data-chart-option");
            optAttr && !optAttr->empty() && *optAttr != attemptedOption_) {
            attemptedOption_ = *optAttr;
            try {
                if (optAttr->size() > kMaxOptionBytes) {
                    throw std::invalid_argument("Chart option JSON exceeds size limit");
                }
                Option parsed;
                std::string parseErr;
                if (!gChart::parse_option(*optAttr, parsed, parseErr)) {
                    throw std::invalid_argument(parseErr.empty() ? "Invalid chart option JSON" : parseErr);
                }
                const Option* optObj = &parsed;
                std::optional<bool> explicitNotMerge;
                if (parsed.contains("option") && parsed["option"].is_object()) {
                    optObj = &parsed["option"];
                    if (parsed.contains("notMerge") && parsed["notMerge"].is_boolean()) {
                        explicitNotMerge = parsed["notMerge"].get<bool>();
                    }
                }
                const bool notMerge = explicitNotMerge.has_value()
                    ? *explicitNotMerge
                    : (element.attribute("data-chart-not-merge")
                           ? parseBoolAttr(element.attribute("data-chart-not-merge"), false)
                           : optObj->contains("series"));
                RenderOptions ro = echarts_.renderOptions();
                ro.animate = animEnabled && morphMs > 0.0f;
                ro.animationDurationMs = morphMs;
                ro.animationEasing = easing;
                echarts_.setRenderOptions(ro);
                echarts_.setOption(*optObj, notMerge);
                morph_.reset();
                baseOption_ = echarts_.getOption();
                activeOption_ = baseOption_;
                currentRows_ = extractInitialRows(baseOption_);
                hits3D_.clear();
                if (allowHostMutations) clear_host_attribute("data-chart-error");
            } catch (const std::exception& err) {
                if (allowHostMutations) {
                    set_host_attribute("data-chart-error", err.what());
                }
            }
        }

        // 4d. JS-like `appendData({seriesIndex, data})` via `data-chart-append`
        if (const auto* appendAttr = element.attribute("data-chart-append");
            appendAttr && !appendAttr->empty() && *appendAttr != attemptedAppend_) {
            attemptedAppend_ = *appendAttr;
            try {
                if (appendAttr->size() > kMaxOptionBytes) {
                    throw std::invalid_argument("Chart appendData payload exceeds size limit");
                }
                Option parsed;
                std::string parseErr;
                if (!gChart::parse_option(*appendAttr, parsed, parseErr)) {
                    throw std::invalid_argument(parseErr.empty() ? "Invalid appendData JSON" : parseErr);
                }
                if (!parsed.contains("data") || !parsed["data"].is_array()) {
                    throw std::invalid_argument("appendData requires a JSON array in 'data'");
                }
                const int seriesIndex = parsed.value("seriesIndex", 0);
                echarts_.appendData(seriesIndex, parsed["data"]);
                activeOption_ = echarts_.getOption();
                hits3D_.clear();
                if (allowHostMutations) clear_host_attribute("data-chart-error");
            } catch (const std::exception& err) {
                if (allowHostMutations) {
                    set_host_attribute("data-chart-error", err.what());
                }
            }
        }

        // 4e. JS-like `dispatchAction(action | actions[])` via `data-chart-action`
        if (const auto* actionAttr = element.attribute("data-chart-action");
            actionAttr && !actionAttr->empty() && *actionAttr != attemptedAction_) {
            attemptedAction_ = *actionAttr;
            try {
                if (actionAttr->size() > kMaxRowsBytes) {
                    throw std::invalid_argument("Chart action payload exceeds size limit");
                }
                if (actionAttr->find('\0') != std::string::npos) {
                    throw std::invalid_argument("Chart action contains embedded NUL");
                }
                const Option parsed = Option::parse(*actionAttr);
                if (parsed.is_object()) {
                    echarts_.dispatchAction(parsed);
                } else if (parsed.is_array()) {
                    for (const auto& act : parsed) {
                        if (act.is_object()) echarts_.dispatchAction(act);
                    }
                } else {
                    throw std::invalid_argument("Chart action must be a JSON object or array of objects");
                }
                hits3D_.clear();
                if (allowHostMutations) clear_host_attribute("data-chart-error");
            } catch (const std::exception& err) {
                if (allowHostMutations) {
                    set_host_attribute("data-chart-error", err.what());
                }
            }
        }

        // 5. Dynamic `data-chart-rows` JSON update + morph animation

        const auto* rowsAttr = element.attribute("data-chart-rows");
        const std::string_view payload = rowsAttr ? std::string_view(*rowsAttr) : std::string_view{};
        if (payload != attemptedRows_) {
            try {
                Option nextRows;
                Option nextOption;
                if (payload.empty()) {
                    nextOption = baseOption_;
                    nextRows = Option::array();
                } else {
                    nextRows = parseAndValidateRows(payload);
                    nextOption = applyRowsToOption(baseOption_, nextRows);
                }
                attemptedRows_ = payload;
                if (animEnabled && morphMs > 0.0f && nextRows.is_array() && !nextRows.empty()) {
                    Option startRows = currentRows_.is_array() && !currentRows_.empty()
                        ? currentRows_
                        : Option::array();
                    morph_ = MorphState{std::move(startRows), nextRows, 0.0f, morphMs, easing};
                    currentRows_ = interpolateRows(morph_->fromRows, morph_->toRows, 0.0f);
                    activeOption_ = applyRowsToOption(baseOption_, currentRows_);
                    RenderOptions ro = echarts_.renderOptions();
                    ro.animate = false;
                    echarts_.setRenderOptions(ro);
                    echarts_.setOption(activeOption_, true);
                } else {
                    morph_.reset();
                    currentRows_ = std::move(nextRows);
                    activeOption_ = std::move(nextOption);
                    RenderOptions ro = echarts_.renderOptions();
                    ro.animate = false;
                    echarts_.setRenderOptions(ro);
                    echarts_.setOption(activeOption_, true);
                }
                hits3D_.clear();
                if (allowHostMutations) clear_host_attribute("data-chart-error");
            } catch (const std::exception& err) {
                if (allowHostMutations) {
                    attemptedRows_ = payload;
                    set_host_attribute("data-chart-error", err.what());
                }
            }
        }
    }

    Option baseOption_;
    Option activeOption_;
    Option currentRows_ = Option::array();
    float viewWidth_ = 480.0f, viewHeight_ = 280.0f;
    float width_ = 480.0f, height_ = 280.0f;
    bool standalone_ = true;
    bool animateDefault_ = false;
    float durationDefaultMs_ = kDefaultMorphDurationMs;
    bool mode3DDefault_ = false;
    bool is3D_ = false;
    float yawDeg_ = -30.0f;
    float pitchDeg_ = 24.0f;
    bool draggingOrbit_ = false;
    bool dragMoved_ = false;
    float dragLastX_ = 0.0f, dragLastY_ = 0.0f;
    std::string boundRows_;
    std::string attemptedRows_;
    std::string attemptedOption_;
    std::string attemptedAction_;
    std::string attemptedAppend_;
    std::string attemptedClear_;
    std::string themeName_ = "default";
    std::string groupName_;

    zr::Color accentColor_{0.314f, 0.439f, 0.867f, 1.0f};
    zr::Color axisColor_{0.329f, 0.333f, 0.353f, 1.0f};
    zr::Color titleColor_{0.235f, 0.235f, 0.255f, 1.0f};
    std::string fontFamily_ = "sans-serif";

    mutable ECharts echarts_;
    std::optional<MorphState> morph_;
    std::optional<gUIkits::UiActivatedItem> hovered3D_;
    mutable std::vector<HitRegion3D> hits3D_;
};

const std::string& propStr(const gUIkits::UiNodeDefinition& node, const char* name) {
    static const std::string kEmpty;
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return kEmpty;
    const auto* val = std::get_if<std::string>(&it->second);
    return val ? *val : kEmpty;
}

bool propBool(const gUIkits::UiNodeDefinition& node, const char* name, bool fallback) {
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return fallback;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b;
    if (const auto* s = std::get_if<std::string>(&it->second)) return parseBoolAttr(s, fallback);
    return fallback;
}

float propNum(const gUIkits::UiNodeDefinition& node, const char* name, float fallback) {
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return fallback;
    if (const auto* f = std::get_if<float>(&it->second)) return std::isfinite(*f) ? *f : fallback;
    if (const auto* s = std::get_if<std::string>(&it->second)) return parseDurationAttr(s, fallback);
    return fallback;
}

} // namespace

gUIkits::WidgetRegistryError register_chart_widget_impl(gUIkits::WidgetRegistry& registry,
                                                        ChartSpecResolver resolve) {
    gUIkits::UiNodeDescriptor schema;
    schema.kind = gUIkits::UiNodeKind::Widget;
    schema.content = gUIkits::UiContentModel::Empty;
    schema.properties = {
        {"spec", gUIkits::UiPropertyKind::String, false},
        {"option", gUIkits::UiPropertyKind::String, false},
        {"theme", gUIkits::UiPropertyKind::String, false},
        {"group", gUIkits::UiPropertyKind::String, false},
        {"dataset", gUIkits::UiPropertyKind::String, false},
        {"animate", gUIkits::UiPropertyKind::Boolean, false},
        {"duration", gUIkits::UiPropertyKind::Number, false},
        {"mode", gUIkits::UiPropertyKind::String, false}
    };
    return registry.register_widget("chart",
        [resolve = std::move(resolve)](const gUIkits::UiNodeDefinition& node) {
            Option initOption = Option::object();
            const auto& name = propStr(node, "spec");
            const auto& inlineOpt = propStr(node, "option");
            if (!name.empty()) {
                const auto spec = resolve ? resolve(name) : nullptr;
                if (!spec || !spec->is_object()) {
                    throw std::invalid_argument("Unknown chart specification: " + name);
                }
                initOption = *spec;
            } else if (!inlineOpt.empty()) {
                std::string err;
                if (!gChart::parse_option(inlineOpt, initOption, err)) {
                    throw std::invalid_argument(err.empty() ? "Invalid inline chart option JSON" : err);
                }
            }
            const bool animate = propBool(node, "animate", false);
            const float duration = propNum(node, "duration", kDefaultMorphDurationMs);
            const auto& modeProp = propStr(node, "mode");
            const bool mode3d = parseMode3DAttr(&modeProp, false);
            const auto& themeProp = propStr(node, "theme");
            const auto& groupProp = propStr(node, "group");
            return std::make_unique<EChartsPlotWidget>(
                std::move(initOption), 480.0f, 280.0f, true, animate, duration, mode3d,
                themeProp.empty() ? std::string("default") : themeProp, groupProp);
        }, std::move(schema));
}

gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry,
                                                  ChartSpecResolver resolve) {
    if (!resolve) {
        return {gUIkits::WidgetRegistryErrorCode::InvalidFactory,
                "Chart requires a host specification resolver"};
    }
    return register_chart_widget_impl(registry, std::move(resolve));
}

gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry) {
    return register_chart_widget_impl(registry, ChartSpecResolver{});
}

std::unique_ptr<gUIkits::Widget> create_guikits_chart_plot(
    const gChart::Option& option, float width, float height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) {
        throw std::invalid_argument("gChart view dimensions must be finite and positive");
    }
    if (!option.is_object()) {
        throw std::invalid_argument("gChart option must be a JSON object");
    }
    return std::make_unique<EChartsPlotWidget>(option, width, height, true);
}

GuiKitsChartResult create_guikits_chart(
    gUIkits::Box& box, const gChart::Option& option, const ChartViewOptions& options) {
    if (!std::isfinite(options.width) || !std::isfinite(options.height) ||
        options.width <= 0.0f || options.height <= 0.0f) {
        return {nullptr, nullptr, "gChart view dimensions must be finite and positive"};
    }
    if (options.accessible_label.empty()) {
        return {nullptr, nullptr, "gChart accessible label must not be empty"};
    }
    if (!option.is_object()) {
        return {nullptr, nullptr, "gChart option must be a JSON object"};
    }

    try {
        auto plot = std::make_unique<EChartsPlotWidget>(option, options.width, options.height, false);
        std::vector<charts::ui::ChartLegendEntry> legends;
        for (const auto& li : plot->legendItems()) {
            std::string val = util::colorToHex(li.color);
            if (legends.empty()) val = "var(--chart-accent, " + val + ")";
            legends.push_back({li.name, li.name, std::move(val)});
        }

        std::string titleText;
        if (option.contains("title")) {
            if (option["title"].is_object()) titleText = option["title"].value("text", std::string{});
            else if (option["title"].is_array() && !option["title"].empty() && option["title"][0].is_object()) {
                titleText = option["title"][0].value("text", std::string{});
            }
        }

        charts::ui::ChartFrameOptions frameOptions;
        frameOptions.title = std::move(titleText);
        frameOptions.chart_id = options.chart_id;
        frameOptions.accessible_label = options.accessible_label;
        const auto assembled = charts::ui::create_chart_frame_with_plot(
            box, frameOptions, legends, std::move(plot),
            options.width, options.height, "gChart");
        return {assembled.frame.root, assembled.plot, {}};
    } catch (const std::exception& err) {
        return {nullptr, nullptr, err.what()};
    }
}

} // namespace gChart::api
