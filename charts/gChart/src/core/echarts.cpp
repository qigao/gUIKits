#include "gChart/core/echarts.h"
#include "gChart/chart/charts.h"
#include "gChart/component/components.h"
#include "gChart/processor/processors.h"
#include "gChart/util/number.h"
#include "gChart/visual/visual.h"
#include "gChart/zrender/animator.h"
#include <gUIkits/motion/timeline.h>
#include "gChart/zrender/painter_gcanvas.h"
#include "gChart/zrender/painter_guikits.h"
#include "gChart/zrender/painter_svg.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_set>

namespace gChart {

namespace {

struct ConnectRegistry {
    std::mutex mu;
    std::unordered_map<std::string, std::vector<ECharts*>> groups;
    std::unordered_set<std::string> connectedGroups;
    int autoGroupCounter = 0;
};

ConnectRegistry& connectRegistry() {
    static ConnectRegistry reg;
    return reg;
}

} // namespace

void connect(std::string_view groupName) {
    if (groupName.empty()) return;
    auto& reg = connectRegistry();
    std::lock_guard<std::mutex> lock(reg.mu);
    reg.connectedGroups.insert(std::string(groupName));
}

void connect(const std::vector<ECharts*>& instances) {
    if (instances.empty()) return;
    std::string groupName;
    {
        auto& reg = connectRegistry();
        std::lock_guard<std::mutex> lock(reg.mu);
        groupName = "__ec_connect_" + std::to_string(++reg.autoGroupCounter);
        reg.connectedGroups.insert(groupName);
    }
    for (ECharts* inst : instances) {
        if (inst) inst->setGroup(groupName);
    }
}

void disconnect(std::string_view groupName) {
    auto& reg = connectRegistry();
    std::lock_guard<std::mutex> lock(reg.mu);
    reg.connectedGroups.erase(std::string(groupName));
}

void registerTheme(const std::string& name, const Option& themeOption) {
    theme::registerTheme(name, themeOption);
}

bool parse_option(std::string_view jsonText, Option& out, std::string& error) {
    try {
        Option parsed = Option::parse(jsonText);
        if (!parsed.is_object()) {
            error = "ECharts option must be a JSON object";
            return false;
        }
        out = std::move(parsed);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

std::unique_ptr<ECharts> init(float width, float height, const std::string& themeName) {
    return std::make_unique<ECharts>(width, height, themeName);
}

ECharts::ECharts(float width, float height, const std::string& themeName)
    : width_((std::max)(1.0f, width)),
      height_((std::max)(1.0f, height)),
      themeOption_(theme::getTheme(themeName)) {}

ECharts::~ECharts() {
    setGroup("");
}

void ECharts::setGroup(const std::string& groupName) {
    if (group_ == groupName) return;
    auto& reg = connectRegistry();
    std::lock_guard<std::mutex> lock(reg.mu);
    if (!group_.empty()) {
        auto it = reg.groups.find(group_);
        if (it != reg.groups.end()) {
            it->second.erase(std::remove(it->second.begin(), it->second.end(), this), it->second.end());
            if (it->second.empty()) reg.groups.erase(it);
        }
    }
    group_ = groupName;
    if (!group_.empty()) {
        reg.groups[group_].push_back(this);
    }
}

static std::optional<int> geoForFinder(const GlobalModel& model, const Option& finder) {
    if (finder.contains("geoIndex")) return finder.value("geoIndex", 0);
    if (finder.contains("seriesIndex")) {
        const auto series = model.getSeriesByIndex(finder.value("seriesIndex", 0));
        if (series && series->coordinateSystem() == "geo") return series->geoIndex();
    }
    return std::nullopt;
}

std::optional<zr::Vec2> ECharts::convertToPixel(const Option& finder, const Option& value) {
    ensurePrepared();
    if (!finder.is_object()) return std::nullopt;

    if (const auto index = geoForFinder(ecModel_, finder)) {
        const auto* geo = coordMgr_.getGeo(*index);
        if (!geo || geo->regions.empty()) return std::nullopt;
        if (value.is_string()) return geo->regionToPoint(value.get_ref<const std::string&>());
        if (value.is_array() && value.size() >= 2) {
            auto lon = util::tryToNumber(value[0]);
            auto lat = util::tryToNumber(value[1]);
            if (lon && lat) return geo->dataToPoint(*lon, *lat);
        }
        return std::nullopt;
    }
    if (finder.contains("polarIndex")) {
        const auto* polar = coordMgr_.getPolar(finder.value("polarIndex", 0));
        if (polar && value.is_array() && value.size() >= 2) {
            auto r = util::tryToNumber(value[0]);
            auto a = util::tryToNumber(value[1]);
            if (r && a) return polar->dataToPoint(*r, *a);
        }
        return std::nullopt;
    }
    if (finder.contains("grid3DIndex") || finder.contains("globeIndex")) {
        return chart::convertToPixel3D(ecModel_, width_, height_, finder, value);
    }
    if (finder.contains("seriesIndex")) {
        if (auto s = ecModel_.getSeriesByIndex(finder.value("seriesIndex", 0))) {
            const auto& cs = s->coordinateSystem();
            if (cs == "cartesian3D" || cs == "globe") {
                return chart::convertToPixel3D(ecModel_, width_, height_, finder, value);
            }
        }
    }
    if (finder.contains("calendarIndex")) {
        const auto* cal = coordMgr_.getCalendar(finder.value("calendarIndex", 0));
        if (cal) {
            if (value.is_string()) return cal->dataToPoint(value.get<std::string>());
            if (value.is_array() && !value.empty() && value[0].is_string()) {
                return cal->dataToPoint(value[0].get<std::string>());
            }
        }
        return std::nullopt;
    }
    if (finder.contains("matrixIndex")) {
        const auto* mat = coordMgr_.getMatrix(finder.value("matrixIndex", 0));
        if (mat && value.is_array() && value.size() >= 2) {
            return mat->dataToPoint(value[0], value[1]);
        }
        return std::nullopt;
    }
    if (finder.contains("singleAxisIndex")) {
        const auto* sa = coordMgr_.getSingleAxis(finder.value("singleAxisIndex", 0));
        if (sa) {
            if (auto n = util::tryToNumber(value)) return sa->dataToPoint(*n);
        }
        return std::nullopt;
    }

    // Default: cartesian2d via xAxisIndex / yAxisIndex / seriesIndex / gridIndex
    int xIdx = finder.value("xAxisIndex", 0);
    int yIdx = finder.value("yAxisIndex", 0);
    if (finder.contains("seriesIndex")) {
        if (auto s = ecModel_.getSeriesByIndex(finder.value("seriesIndex", 0))) {
            xIdx = s->xAxisIndex();
            yIdx = s->yAxisIndex();
        }
    }
    auto cart = coordMgr_.getCartesian(xIdx, yIdx);
    if (!cart || !value.is_array() || value.size() < 2) return std::nullopt;
    double xv = 0.0, yv = 0.0;
    if (value[0].is_string() && cart->xAxis && cart->xAxis->type() == AxisType::Category) {
        const auto* ord = static_cast<const OrdinalScale*>(cart->xAxis->scale());
        xv = static_cast<double>(ord->meta().getOrdinal(value[0].get_ref<const std::string&>()));
    } else if (auto n = util::tryToNumber(value[0])) {
        xv = *n;
    } else {
        return std::nullopt;
    }
    if (value[1].is_string() && cart->yAxis && cart->yAxis->type() == AxisType::Category) {
        const auto* ord = static_cast<const OrdinalScale*>(cart->yAxis->scale());
        yv = static_cast<double>(ord->meta().getOrdinal(value[1].get_ref<const std::string&>()));
    } else if (auto n = util::tryToNumber(value[1])) {
        yv = *n;
    } else {
        return std::nullopt;
    }
    return cart->dataToPoint(xv, yv);
}

std::optional<Option> ECharts::convertFromPixel(const Option& finder, zr::Vec2 point) {
    ensurePrepared();
    if (!finder.is_object()) return std::nullopt;
    if (const auto index = geoForFinder(ecModel_, finder)) {
        const auto* geo = coordMgr_.getGeo(*index);
        if (!geo) return std::nullopt;
        const auto position = geo->pointToData(point);
        if (!position) return std::nullopt;
        return Option::array({position->x, position->y});
    }
    if (finder.contains("singleAxisIndex")) {
        const auto* sa = coordMgr_.getSingleAxis(finder.value("singleAxisIndex", 0));
        if (sa && sa->axis) {
            return Option(sa->axis->coordToData(sa->orient == "vertical" ? point.y : point.x));
        }
        return std::nullopt;
    }
    int xIdx = finder.value("xAxisIndex", 0);
    int yIdx = finder.value("yAxisIndex", 0);
    if (finder.contains("seriesIndex")) {
        if (auto s = ecModel_.getSeriesByIndex(finder.value("seriesIndex", 0))) {
            xIdx = s->xAxisIndex();
            yIdx = s->yAxisIndex();
        }
    }
    auto cart = coordMgr_.getCartesian(xIdx, yIdx);
    if (!cart || !cart->xAxis || !cart->yAxis) return std::nullopt;
    return Option::array({cart->xAxis->coordToData(point.x), cart->yAxis->coordToData(point.y)});
}

void ECharts::setOption(const Option& option, bool notMerge) {
    if (notMerge) {
        typedSeriesData_.clear();
        // Data-only refreshes keep the current viewport. A new map or
        // explicit change of view must start at its own center and zoom.
        const auto& previous = getOption();
        if (previous.contains("geo") != option.contains("geo") ||
            (previous.contains("geo") && previous["geo"] != option["geo"])) {
            ecModel_.roamState() = {};
            handlePointerLeave();
        }
    }
    optionManager_.setOption(option, notMerge);
    captureTransition_ = true;
    modelDirty_ = true;
    sceneDirty_ = true;

    // Sync timeline autoPlay / playInterval if present
    timelinePlaying_ = false;
    timelineElapsedMs_ = 0.0f;
    timelineIntervalMs_ = 2000.0f;
    const auto& resolved = optionManager_.getResolvedOption();
    if (resolved.is_object() && resolved.contains("timeline") && resolved["timeline"].is_object()) {
        const auto& tl = resolved["timeline"];
        timelinePlaying_ = tl.value("autoPlay", false);
        timelineIntervalMs_ = (std::max)(100.0f, tl.value("playInterval", 2000.0f));
    }

    const bool optionAnim = option.is_object() && option.contains("animation")
        ? option.value("animation", true)
        : renderOpts_.animate;
    if (renderOpts_.animate && optionAnim) {
        animActive_ = true;
        animElapsedMs_ = 0.0f;
        animDurationMs_ = option.is_object() && option.contains("animationDuration")
            ? option.value("animationDuration", renderOpts_.animationDurationMs)
            : renderOpts_.animationDurationMs;
        if (!std::isfinite(animDurationMs_) || animDurationMs_ <= 0.0f) {
            animActive_ = false;
            animProgress_ = 1.0f;
        } else {
            animProgress_ = 0.001f;
        }
    } else {
        animActive_ = false;
        animProgress_ = 1.0f;
    }
}

bool ECharts::setOptionJson(std::string_view jsonText, std::string& error, bool notMerge) {
    Option parsed;
    if (!parse_option(jsonText, parsed, error)) return false;
    setOption(parsed, notMerge);
    return true;
}

void ECharts::appendData(int seriesIndex, const Option& data) {
    optionManager_.appendSeriesData(seriesIndex, data);
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::appendData(int seriesIndex, const Option& data, float transitionMs) {
    appendData(seriesIndex, data);
    captureTransition_ = true;
    if (!renderOpts_.animate || !std::isfinite(transitionMs) || transitionMs <= 0.0f) {
        finishAnimation();
        return;
    }
    animActive_ = true;
    animDurationMs_ = transitionMs;
    animElapsedMs_ = 0.0f;
    animProgress_ = 0.001f;
}

void ECharts::appendData(const Option& params) {
    if (!params.is_object() || !params.contains("data")) return;
    appendData(params.value("seriesIndex", 0), params["data"]);
}

void ECharts::setTypedSeriesData(int seriesIndex, TypedSeriesData data) {
    if (seriesIndex < 0) return;
    typedSeriesData_[seriesIndex] = std::move(data);
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::appendTypedData(int seriesIndex, const TypedSeriesData& data) {
    if (seriesIndex < 0 || data.empty()) return;
    auto& dst = typedSeriesData_[seriesIndex];
    const std::size_t nCols = data.columns.size();
    const std::size_t nRows = data.rowCount();
    if (dst.columns.empty()) {
        dst = data;
    } else {
        const auto firstRow = dst.rowCount();
        if (dst.columns.size() < nCols) dst.columns.resize(nCols);
        for (std::size_t c = 0; c < nCols; ++c) {
            auto& dcol = dst.columns[c];
            const auto& scol = data.columns[c];
            dcol.insert(dcol.end(), scol.begin(), scol.end());
        }
        if (!data.labels.empty() || !dst.labels.empty()) {
            // Keep labels aligned when earlier batches omitted them.
            dst.labels.resize(firstRow);
            dst.labels.insert(dst.labels.end(), data.labels.begin(), data.labels.end());
            dst.labels.resize(firstRow + nRows);
        }
    }
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::clearTypedSeriesData() {
    if (typedSeriesData_.empty()) return;
    typedSeriesData_.clear();
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::setTooltipFormatter(TooltipFormatterFn fn) {
    formatters_.tooltip = std::move(fn);
    sceneDirty_ = true;
}

void ECharts::setAxisLabelFormatter(AxisLabelFormatterFn fn) {
    formatters_.axisLabel = std::move(fn);
    sceneDirty_ = true;
}

void ECharts::clear() {
    optionManager_.clear();
    typedSeriesData_.clear();
    storage_.clear();
    hovered_.reset();
    selected_.reset();
    legendItems_.clear();
    captureTransition_ = false;
    prevTransitionGeom_.clear();
    ecModel_.clearTreemapRoots();
    ecModel_.clearSunburstRoots();
    ecModel_.clearTreeCollapsed();
    ecModel_.clearVisualMapStates();
    ecModel_.clearPieSelected();
    ecModel_.resetView3D();
    ecModel_.brushAreas().clear();
    ecModel_.roamState() = GlobalModel::RoamState{};
    timelinePlaying_ = false;
    animActive_ = false;
    animProgress_ = 1.0f;
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::resize(float width, float height) {
    const float w = (std::max)(1.0f, width);
    const float h = (std::max)(1.0f, height);
    if (std::abs(w - width_) < 0.01f && std::abs(h - height_) < 0.01f) return;
    width_ = w;
    height_ = h;
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::setTheme(const Option& themeOption) {
    themeOption_ = themeOption;
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::setThemeName(const std::string& themeName) {
    setTheme(theme::getTheme(themeName));
}

void ECharts::setThemeOverrides(const ThemeOverrides& overrides) {
    themeOverrides_ = overrides;
    modelDirty_ = true;
    sceneDirty_ = true;
}

void ECharts::setRenderOptions(const RenderOptions& opts) {
    if (opts.showTitle != renderOpts_.showTitle || opts.showLegend != renderOpts_.showLegend)
        sceneDirty_ = true;
    renderOpts_ = opts;
    if (!opts.animate && animActive_) finishAnimation();
}

void ECharts::setSelection(std::optional<SelectionInfo> sel) {
    const bool same = selected_.has_value() == sel.has_value() &&
        (!sel || (selected_->id == sel->id && selected_->series == sel->series));
    if (same) return;
    selected_ = std::move(sel);
    sceneDirty_ = true;
}

void ECharts::dispatchAction(const Option& action) {
    if (!action.is_object()) return;
    ensurePrepared();
    const std::string type = action.value("type", std::string{});
    if (type == "legendToggleSelect") {
        const std::string name = action.value("name", std::string{});
        if (!name.empty()) {
            ecModel_.toggleLegend(name);
            modelDirty_ = true;
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "legendselectchanged";
            ep.name = name;
            emitEvent("legendselectchanged", ep);
        }
    } else if (type == "dataZoom") {
        const int idx = action.value("dataZoomIndex", 0);
        auto& windows = ecModel_.zoomWindows();
        if (idx >= 0 && static_cast<std::size_t>(idx) < windows.size()) {
            if (action.contains("start") && action["start"].is_number()) {
                windows[static_cast<std::size_t>(idx)].start = std::clamp(action["start"].get<double>(), 0.0, 99.0);
            }
            if (action.contains("end") && action["end"].is_number()) {
                windows[static_cast<std::size_t>(idx)].end = std::clamp(action["end"].get<double>(), 1.0, 100.0);
            }
            if (windows[static_cast<std::size_t>(idx)].start >= windows[static_cast<std::size_t>(idx)].end) {
                windows[static_cast<std::size_t>(idx)].end =
                    (std::min)(100.0, windows[static_cast<std::size_t>(idx)].start + 5.0);
            }
            modelDirty_ = true;
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "datazoom";
            emitEvent("datazoom", ep);
        }
    } else if (type == "select") {
        SelectionInfo sel;
        sel.id = action.value("id", action.value("name", std::string{}));
        sel.series = action.value("seriesName", std::string{});
        setSelection(sel);
    } else if (type == "unselect") {
        setSelection(std::nullopt);
    } else if (type == "timelineChange") {
        captureTransition_ = true;
        const int idx = action.value("currentIndex", 0);
        optionManager_.setTimelineIndex(idx);
        modelDirty_ = true;
        sceneDirty_ = true;
        if (renderOpts_.animate && animDurationMs_ > 0.0f && std::isfinite(animDurationMs_)) {
            animActive_ = true;
            animElapsedMs_ = 0.0f;
            animProgress_ = 0.001f;
        }
        EventParams ep;
        ep.type = "timelinechanged";
        ep.dataIndex = optionManager_.timelineIndex();
        emitEvent("timelinechanged", ep);
    } else if (type == "timelinePlayChange") {
        timelinePlaying_ = action.value("playState", !timelinePlaying_);
        timelineElapsedMs_ = 0.0f;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "timelineplaychanged";
        ep.value = timelinePlaying_ ? 1.0 : 0.0;
        emitEvent("timelineplaychanged", ep);
    } else if (type == "brush") {
        auto& areas = ecModel_.brushAreas();
        areas.clear();
        if (action.contains("areas") && action["areas"].is_array()) {
            for (const auto& a : action["areas"]) {
                if (!a.is_object()) continue;
                GlobalModel::BrushArea ba;
                ba.brushType = a.value("brushType", std::string("rect"));
                if (a.contains("coordRange") && a["coordRange"].is_array() && a["coordRange"].size() >= 2) {
                    ba.coordSpace = true;
                    const auto& cr = a["coordRange"];
                    if (cr[0].is_array() && cr[0].size() >= 2 && cr[1].is_array() && cr[1].size() >= 2) {
                        ba.rangeX0 = cr[0][0].get<double>();
                        ba.rangeX1 = cr[0][1].get<double>();
                        ba.rangeY0 = cr[1][0].get<double>();
                        ba.rangeY1 = cr[1][1].get<double>();
                    } else if (cr[0].is_number() && cr[1].is_number()) {
                        ba.rangeX0 = cr[0].get<double>();
                        ba.rangeX1 = cr[1].get<double>();
                    }
                } else if (a.contains("range") && a["range"].is_array() && a["range"].size() >= 2) {
                    const auto& rg = a["range"];
                    if (ba.brushType == "polygon") {
                        for (const auto& pt : rg) {
                            if (pt.is_array() && pt.size() >= 2) {
                                ba.polygon.push_back({pt[0].get<float>(), pt[1].get<float>()});
                            }
                        }
                    } else if (rg[0].is_array() && rg[0].size() >= 2 && rg[1].is_array() && rg[1].size() >= 2) {
                        const float x0 = rg[0][0].get<float>(), x1 = rg[0][1].get<float>();
                        const float y0 = rg[1][0].get<float>(), y1 = rg[1][1].get<float>();
                        ba.rect = {(std::min)(x0, x1), (std::min)(y0, y1), std::abs(x1 - x0), std::abs(y1 - y0)};
                    }
                }
                areas.push_back(std::move(ba));
            }
        }
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "brushselected";
        ep.value = static_cast<double>(areas.size());
        emitEvent("brushselected", ep);
    } else if (type == "restore") {
        handlePointerLeave();
        ecModel_.setMagicTypeOverride("");
        ecModel_.setDataViewVisible(false);
        ecModel_.brushAreas().clear();
        ecModel_.roamState() = GlobalModel::RoamState{};
        ecModel_.clearTreemapRoots();
        ecModel_.clearSunburstRoots();
        ecModel_.clearTreeCollapsed();
        ecModel_.clearVisualMapStates();
        ecModel_.clearPieSelected();
        ecModel_.resetView3D();
        for (auto& zw : ecModel_.zoomWindows()) { zw.start = 0.0; zw.end = 100.0; }
        for (auto& kv : ecModel_.legendSelected()) kv.second = true;
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "restore";
        emitEvent("restore", ep);
    } else if (type == "view3D") {
        auto& v3 = ecModel_.view3DState();
        if (action.contains("preset") && action["preset"].is_string()) {
            const auto& p = action["preset"].get_ref<const std::string&>();
            if (p == "isometric") { v3.alpha = 35.264f; v3.beta = 45.0f; v3.orthographic = true; v3.panX = 0.0f; v3.panY = 0.0f; }
            else if (p == "top") { v3.alpha = 82.0f; v3.beta = 0.0f; v3.panX = 0.0f; v3.panY = 0.0f; }
            else if (p == "front") { v3.alpha = 4.0f; v3.beta = 0.0f; v3.panX = 0.0f; v3.panY = 0.0f; }
            else if (p == "side") { v3.alpha = 4.0f; v3.beta = 90.0f; v3.panX = 0.0f; v3.panY = 0.0f; }
            else if (p == "reset") { v3.alpha = 26.0f; v3.beta = 34.0f; v3.distance = 3.85f; v3.orthographic = false; v3.panX = 0.0f; v3.panY = 0.0f; }
        }
        if (action.contains("alpha") && action["alpha"].is_number()) {
            v3.alpha = std::clamp(action["alpha"].get<float>(), v3.minAlpha, v3.maxAlpha);
        }
        if (action.contains("beta") && action["beta"].is_number()) {
            v3.beta = action["beta"].get<float>();
        }
        if (action.contains("distance") && action["distance"].is_number()) {
            const float d = action["distance"].get<float>();
            const float normD = d > 20.0f ? (d / 48.0f) : d;
            v3.distance = std::clamp(normD, v3.minDistance, v3.maxDistance);
        }
        if (action.contains("panX") && action["panX"].is_number()) {
            v3.panX = action["panX"].get<float>();
        }
        if (action.contains("panY") && action["panY"].is_number()) {
            v3.panY = action["panY"].get<float>();
        }
        if (action.contains("projection") && action["projection"].is_string()) {
            v3.orthographic = (action["projection"].get_ref<const std::string&>() == "orthographic");
        }
        if (action.contains("orthographicSize") && action["orthographicSize"].is_number()) {
            v3.orthographicSize = std::clamp(action["orthographicSize"].get<float>(), 30.0f, 320.0f);
        }
        v3.initialized = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "view3dchange";
        emitEvent("view3dchange", ep);
    } else if (type == "treemapRootToNode") {
        const int sIdx = action.value("seriesIndex", 0);
        const std::string targetId = action.value("targetNodeId",
            action.value("targetNode", action.value("name", action.value("id", std::string{}))));
        ecModel_.setTreemapRootId(sIdx, targetId);
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "treemaprootchange";
        ep.seriesIndex = sIdx;
        ep.id = targetId;
        ep.name = targetId;
        emitEvent("treemaprootchange", ep);
    } else if (type == "sunburstRootToNode") {
        const int sIdx = action.value("seriesIndex", 0);
        const std::string targetId = action.value("targetNodeId",
            action.value("targetNode", action.value("name", action.value("id", std::string{}))));
        ecModel_.setSunburstRootId(sIdx, targetId);
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "sunburstrootchange";
        ep.seriesIndex = sIdx;
        ep.id = targetId;
        ep.name = targetId;
        emitEvent("sunburstrootchange", ep);
    } else if (type == "treeExpandAndCollapse") {
        const int sIdx = action.value("seriesIndex", 0);
        const std::string nodeId = action.value("dataId", action.value("id", action.value("name", std::string{})));
        if (!nodeId.empty()) {
            const bool nextCollapsed = action.contains("collapsed") && action["collapsed"].is_boolean()
                ? action["collapsed"].get<bool>()
                : !ecModel_.treeNodeCollapsed(sIdx, nodeId).value_or(false);
            ecModel_.setTreeNodeCollapsed(sIdx, nodeId, nextCollapsed);
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "treeexpandandcollapse";
            ep.seriesIndex = sIdx;
            ep.id = nodeId;
            ep.name = nodeId;
            ep.value = nextCollapsed ? 1.0 : 0.0;
            emitEvent("treeexpandandcollapse", ep);
        }
    } else if (type == "selectDataRange") {
        const int vmIdx = action.value("visualMapIndex", 0);
        auto& vmStates = ecModel_.visualMapStates();
        if (vmIdx >= 0 && static_cast<std::size_t>(vmIdx) < vmStates.size()) {
            auto& st = vmStates[static_cast<std::size_t>(vmIdx)];
            if (action.contains("selected") && action["selected"].is_array() && action["selected"].size() >= 2) {
                const double r0 = action["selected"][0].get<double>();
                const double r1 = action["selected"][1].get<double>();
                st.rangeMin = (std::min)(r0, r1);
                st.rangeMax = (std::max)(r0, r1);
                st.hasRange = true;
            } else if (action.contains("pieceIndex") && action["pieceIndex"].is_number_integer()) {
                const int pIdx = action["pieceIndex"].get<int>();
                if (action.contains("selected") && action["selected"].is_boolean()) {
                    st.pieceSelected[pIdx] = action["selected"].get<bool>();
                } else {
                    ecModel_.toggleVisualMapPiece(vmIdx, pIdx);
                }
            } else if (action.contains("selected") && action["selected"].is_object()) {
                for (auto it = action["selected"].begin(); it != action["selected"].end(); ++it) {
                    if (it.value().is_boolean()) {
                        try {
                            st.pieceSelected[std::stoi(it.key())] = it.value().get<bool>();
                        } catch (...) {}
                    }
                }
            }
            modelDirty_ = true;
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "datarangeselected";
            ep.seriesIndex = vmIdx;
            emitEvent("datarangeselected", ep);
        }
    } else if (type == "pieSelect" || type == "pieUnSelect" || type == "pieToggleSelect") {
        const int sIdx = action.value("seriesIndex", 0);
        std::string itemId = action.value("id", action.value("name", std::string{}));
        if (itemId.empty() && action.contains("dataIndex") && action["dataIndex"].is_number_integer()) {
            const int dIdx = action["dataIndex"].get<int>();
            if (auto s = ecModel_.getSeriesByIndex(sIdx)) {
                if (dIdx >= 0 && static_cast<std::size_t>(dIdx) < s->data().count()) {
                    itemId = s->data().item(static_cast<std::size_t>(dIdx)).id;
                }
            }
        }
        if (!itemId.empty()) {
            bool singleMode = true;
            if (auto s = ecModel_.getSeriesByIndex(sIdx)) {
                if (const auto* sm = s->getRaw("selectedMode", true)) {
                    if (sm->is_string() && *sm == "multiple") singleMode = false;
                }
            }
            const bool cur = ecModel_.isPieSliceSelected(sIdx, itemId);
            const bool next = (type == "pieSelect") ? true : (type == "pieUnSelect" ? false : !cur);
            ecModel_.setPieSliceSelected(sIdx, itemId, next, singleMode);
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "pieselectchanged";
            ep.seriesIndex = sIdx;
            ep.id = itemId;
            ep.name = itemId;
            ep.value = next ? 1.0 : 0.0;
            emitEvent("pieselectchanged", ep);
        }
    } else if (type == "magicType") {
        const std::string nextType = action.value("currentType", std::string{});
        ecModel_.setMagicTypeOverride(ecModel_.magicTypeOverride() == nextType ? "" : nextType);
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "magictypechanged";
        ep.name = ecModel_.magicTypeOverride();
        emitEvent("magictypechanged", ep);
    } else if (type == "legendSelect" || type == "legendUnSelect") {
        const std::string name = action.value("name", std::string{});
        if (!name.empty()) {
            ecModel_.legendSelected()[name] = (type == "legendSelect");
            modelDirty_ = true;
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "legendselectchanged";
            ep.name = name;
            emitEvent("legendselectchanged", ep);
        }
    } else if (type == "legendAllSelect") {
        for (const auto& li : legendItems_) ecModel_.legendSelected()[li.name] = true;
        for (auto& kv : ecModel_.legendSelected()) kv.second = true;
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "legendselectchanged";
        emitEvent("legendselectchanged", ep);
    } else if (type == "legendInverseSelect") {
        for (const auto& li : legendItems_) {
            ecModel_.legendSelected()[li.name] = !ecModel_.isLegendSelected(li.name);
        }
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "legendselectchanged";
        emitEvent("legendselectchanged", ep);
    } else if (type == "legendScroll") {
        const int nextPage = action.value("scrollDataIndex", ecModel_.legendScrollIndex());
        ecModel_.setLegendScrollIndex(nextPage);
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "legendscroll";
        ep.dataIndex = ecModel_.legendScrollIndex();
        emitEvent("legendscroll", ep);
    } else if (type == "highlight" || type == "showTip") {
        const int sIdx = action.value("seriesIndex", 0);
        const int dIdx = action.value("dataIndex", -1);
        const std::string name = action.value("name", std::string{});
        for (const zr::Displayable* el : storage_.getDisplayList()) {
            if (!el || !el->ecData.hasDatum) continue;
            const bool matchIdx = (dIdx >= 0 && el->ecData.seriesIndex == sIdx && el->ecData.dataIndex == dIdx);
            const bool matchName = (!name.empty() && (el->ecData.dataName == name || el->ecData.dataId == name));
            if (matchIdx || matchName) {
                const auto br = el->getWorldTransform().transformRect(el->getBoundingRect());
                HoverInfo info;
                info.seriesIndex = el->ecData.seriesIndex;
                info.dataIndex = el->ecData.dataIndex;
                info.id = el->ecData.dataId;
                info.name = el->ecData.dataName;
                info.seriesName = el->ecData.seriesName;
                info.value = el->ecData.value;
                info.pointerX = br.cx();
                info.pointerY = br.cy();
                hovered_ = info;
                sceneDirty_ = true;
                break;
            }
        }
    } else if (type == "downplay" || type == "hideTip") {
        if (hovered_.has_value()) {
            hovered_.reset();
            sceneDirty_ = true;
        }
    }

    // Propagate linked actions to connected peer instances in the same group
    if (!propagatingAction_ && !group_.empty() &&
        (type == "highlight" || type == "downplay" || type == "showTip" || type == "hideTip" ||
         type == "legendToggleSelect" || type == "legendSelect" || type == "legendUnSelect" ||
         type == "dataZoom")) {
        std::vector<ECharts*> peers;
        {
            auto& reg = connectRegistry();
            std::lock_guard<std::mutex> lock(reg.mu);
            if (reg.connectedGroups.count(group_)) {
                auto it = reg.groups.find(group_);
                if (it != reg.groups.end()) peers = it->second;
            }
        }
        propagatingAction_ = true;
        for (ECharts* peer : peers) {
            if (peer && peer != this && !peer->propagatingAction_) {
                peer->propagatingAction_ = true;
                peer->dispatchAction(action);
                peer->propagatingAction_ = false;
            }
        }
        propagatingAction_ = false;
    }
}

void ECharts::on(const std::string& eventName, EventHandler handler) {
    listeners_[eventName].push_back(std::move(handler));
}

void ECharts::off(const std::string& eventName) {
    listeners_.erase(eventName);
}

void ECharts::emitEvent(const std::string& eventName, const EventParams& params) {
    auto it = listeners_.find(eventName);
    if (it == listeners_.end()) return;
    for (const auto& cb : it->second) {
        if (cb) cb(params);
    }
}

void ECharts::update(float deltaMs) {
    if (!std::isfinite(deltaMs) || deltaMs <= 0.0f) return;
    if (animActive_) {
        animElapsedMs_ += deltaMs;
        // Standalone ECharts callers supply deltas. Use Motion for the time
        // interval, preserving the ECharts-specific easing names and overshoot.
        gUIkits::motion::Transition track;
        track.duration_ms = animDurationMs_;
        track.easing_type = gUIkits::EasingType::Linear;
        if (track.is_complete(animElapsedMs_)) {
            finishAnimation();
        } else {
            animProgress_ = zr::evaluateEasing(renderOpts_.animationEasing, track.progress(animElapsedMs_));
            sceneDirty_ = true;
        }
    }
    if (timelinePlaying_) {
        timelineElapsedMs_ += deltaMs;
        if (timelineElapsedMs_ >= timelineIntervalMs_) {
            timelineElapsedMs_ = std::fmod(timelineElapsedMs_, timelineIntervalMs_);
            dispatchAction(Option{{"type", "timelineChange"}, {"currentIndex", optionManager_.timelineIndex() + 1}});
        }
    }
    if (ecModel_.has3DScene()) {
        auto& v3 = ecModel_.view3DState();
        bool changed3d = false;
        if (v3.autoRotate && !draggingOrbit3D_) {
            v3.beta = std::fmod(v3.beta + v3.autoRotateDir * v3.autoRotateSpeed * (deltaMs * 0.001f), 360.0f);
            changed3d = true;
        }
        if (ecModel_.hasAnimated3DEffect()) {
            v3.effectPhase = std::fmod(v3.effectPhase + deltaMs * 0.00035f, 1.0f);
            changed3d = true;
        }
        if (changed3d) sceneDirty_ = true;
    }
}

void ECharts::setMotionProgress(float progress) {
    if (!std::isfinite(progress)) return;
    progress = std::clamp(progress, 0.0f, 1.0f);
    animActive_ = false;
    if (animProgress_ == progress) return;
    animProgress_ = progress;
    sceneDirty_ = true;
}

void ECharts::finishAnimation() {
    setMotionProgress(1.0f);
}

void ECharts::ensurePrepared() {
    if (modelDirty_) {
        // ECharts staged pipeline: Model -> Typed Fast-Path -> Filter -> Stack -> Visual -> CoordinateSystem
        ecModel_.init(optionManager_.getResolvedOptionForViewport(width_, height_), themeOption_, themeOverrides_);
        // The new model identifies which series need the last painted geometry.
        // Keep that snapshot for backward seeks until the next data replacement.
        if (captureTransition_) {
            snapshotTransitionGeometry();
            captureTransition_ = false;
        }
        if (!typedSeriesData_.empty()) {
            for (const auto& [sIdx, typed] : typedSeriesData_) {
                if (auto s = ecModel_.getSeriesByIndex(sIdx)) {
                    s->data().initFromTyped(typed);
                }
            }
        }
        processor::runDataFilter(ecModel_);
        processor::runDataStack(ecModel_);
        visual::runVisualPipeline(ecModel_);
        coordMgr_.create(ecModel_, width_, height_);
        modelDirty_ = false;
        sceneDirty_ = true;
    }
    if (sceneDirty_) {
        rebuildScene();
        sceneDirty_ = false;
    }
}

void ECharts::rebuildScene() {
    storage_.clear();

    RenderContext ctx{
        ecModel_,
        coordMgr_,
        storage_,
        width_,
        height_,
        animProgress_,
        renderOpts_.showTitle,
        renderOpts_.showLegend,
        hovered_,
        selected_,
        {},
        &formatters_
    };

    // 1. Collect legend metadata
    component::collectLegendItems(ctx);
    legendItems_ = ctx.legendItems;

    // 2. Render coordinate system backgrounds & axes (all 8 ECharts 6.1.0 coordinate systems)
    component::renderGridAndAxes(ctx);
    component::renderPolarAxes(ctx);
    component::renderRadarCoord(ctx);
    component::renderGeoBase(ctx);
    component::renderSingleAxes(ctx);
    component::renderParallelAxes(ctx);
    component::renderCalendars(ctx);
    component::renderMatrices(ctx);

    // 3. Render all visible series views (plus unified ECharts-GL 3D scene if present)
    if (ecModel_.has3DScene()) {
        chart::render3DScene(ctx);
    }
    const bool canMorph = animProgress_ < 1.0f && !prevTransitionGeom_.empty();
    for (const auto& s : ecModel_.series()) {
        if (canMorph) {
            const auto prev = prevTransitionGeom_.find(s->seriesIndex());
            // Morph to final geometry without also applying an entrance effect.
            if (prev != prevTransitionGeom_.end() && !prev->second.empty()) ctx.animProgress = 1.0f;
        }
        chart::renderSeries(*s, ctx);
        ctx.animProgress = animProgress_;
    }

    // 3b. UniversalTransition smooth morphing from previous state when animating
    if (canMorph) applyTransitionMorph();

    // 4. Axis break overlays & label overlap avoidance pass
    component::renderAxisBreaks(ctx);
    component::applyLabelLayoutPass(ctx);

    // 5. Render overlay components (Title, Legend, VisualMap, DataZoom, Timeline, Toolbox, Brush, Thumbnail, AxisPointer, Graphic, DataView, Tooltip)
    component::renderTitle(ctx);
    component::renderLegend(ctx);
    component::renderVisualMap(ctx);
    component::renderDataZoom(ctx);
    component::renderTimeline(ctx, optionManager_.timelineIndex(), timelinePlaying_);
    component::renderToolbox(ctx);
    component::renderBrush(ctx);
    component::renderThumbnail(ctx);
    component::renderAxisPointer(ctx);
    component::renderGraphic(ctx);
    component::renderDataViewOverlay(ctx);
    component::renderTooltip(ctx);
}

std::optional<HoverInfo> ECharts::hitTest(float x, float y) {
    ensurePrepared();
    zr::Displayable* hit = storage_.pickDatum(x, y);
    if (!hit || !hit->ecData.hasDatum) return std::nullopt;
    HoverInfo info;
    info.seriesIndex = hit->ecData.seriesIndex;
    info.dataIndex = hit->ecData.dataIndex;
    info.id = hit->ecData.dataId;
    info.name = hit->ecData.dataName;
    info.seriesName = hit->ecData.seriesName;
    info.value = hit->ecData.value;
    info.pointerX = x;
    info.pointerY = y;
    return info;
}

void ECharts::snapshotTransitionGeometry() {
    prevTransitionGeom_.clear();
    for (const auto& s : ecModel_.series()) {
        const auto* transition = s->getRaw("universalTransition", true);
        if (transition && ((transition->is_boolean() && transition->get<bool>()) ||
                           (transition->is_object() && transition->value("enabled", true)))) {
            prevTransitionGeom_.try_emplace(s->seriesIndex());
        }
    }
    if (prevTransitionGeom_.empty()) return;
    const auto& list = storage_.getDisplayList();
    for (const zr::Displayable* el : list) {
        if (!el || !el->ecData.hasDatum || el->ecData.dataId.empty()) continue;
        auto series = prevTransitionGeom_.find(el->ecData.seriesIndex);
        if (series == prevTransitionGeom_.end()) continue;
        ElementSnapshot snap;
        snap.type = el->type();
        if (el->type() == zr::ElementType::Rect) {
            const auto& r = static_cast<const zr::Rect&>(*el);
            snap.a = r.rx; snap.b = r.ry; snap.c = r.width; snap.d = r.height;
        } else if (el->type() == zr::ElementType::Circle) {
            const auto& c = static_cast<const zr::Circle&>(*el);
            snap.a = c.cx; snap.b = c.cy; snap.c = c.r;
        } else if (el->type() == zr::ElementType::Sector) {
            const auto& s = static_cast<const zr::Sector&>(*el);
            snap.a = s.cx; snap.b = s.cy; snap.c = s.r0; snap.d = s.r;
            snap.e = s.startAngle; snap.f = s.endAngle;
        } else {
            continue;
        }
        series->second[el->ecData.dataId] = snap;
    }
}

void ECharts::applyTransitionMorph() {
    const float t = std::clamp(animProgress_, 0.0f, 1.0f);
    auto lerp = [t](float a, float b) { return a + (b - a) * t; };

    const auto& list = storage_.getDisplayList();
    for (zr::Displayable* el : list) {
        if (!el || !el->ecData.hasDatum || el->ecData.dataId.empty()) continue;
        const auto series = prevTransitionGeom_.find(el->ecData.seriesIndex);
        if (series == prevTransitionGeom_.end()) continue;
        const auto it = series->second.find(el->ecData.dataId);
        if (it == series->second.end() || it->second.type != el->type()) continue;
        const auto& prev = it->second;
        if (el->type() == zr::ElementType::Rect) {
            auto& r = static_cast<zr::Rect&>(*el);
            r.rx = lerp(prev.a, r.rx);
            r.ry = lerp(prev.b, r.ry);
            r.width = lerp(prev.c, r.width);
            r.height = lerp(prev.d, r.height);
        } else if (el->type() == zr::ElementType::Circle) {
            auto& c = static_cast<zr::Circle&>(*el);
            c.cx = lerp(prev.a, c.cx);
            c.cy = lerp(prev.b, c.cy);
            c.r = lerp(prev.c, c.r);
        } else if (el->type() == zr::ElementType::Sector) {
            auto& s = static_cast<zr::Sector&>(*el);
            s.cx = lerp(prev.a, s.cx);
            s.cy = lerp(prev.b, s.cy);
            s.r0 = lerp(prev.c, s.r0);
            s.r = lerp(prev.d, s.r);
            s.startAngle = lerp(prev.e, s.startAngle);
            s.endAngle = lerp(prev.f, s.endAngle);
        }
    }
}

bool ECharts::handlePointerDown(float x, float y) {
    ensurePrepared();
    zr::Displayable* hit = storage_.pick(x, y);

    if (hit && hit->ecData.isDataZoomHandle) {
        const int idx = hit->ecData.componentIndex;
        const auto& windows = ecModel_.zoomWindows();
        if (idx >= 0 && static_cast<std::size_t>(idx) < windows.size()) {
            draggingZoomIdx_ = idx;
            draggingZoomKind_ = hit->ecData.dataZoomHandleKind;
            draggingZoomVertical_ = hit->ecData.isDataZoomVertical;
            dragStartX_ = x;
            dragStartY_ = y;
            dragInitStart_ = windows[static_cast<std::size_t>(idx)].start;
            dragInitEnd_ = windows[static_cast<std::size_t>(idx)].end;
            return true;
        }
    }

    if (hit && hit->ecData.isVisualMapHandle) {
        const int vmIdx = hit->ecData.componentIndex;
        const auto& vmStates = ecModel_.visualMapStates();
        if (vmIdx >= 0 && static_cast<std::size_t>(vmIdx) < vmStates.size()) {
            draggingVmIdx_ = vmIdx;
            draggingVmKind_ = hit->ecData.visualMapHandleKind;
            draggingVmVertical_ = hit->ecData.isVisualMapVertical;
            vmDragStartX_ = x;
            vmDragStartY_ = y;
            vmInitMin_ = vmStates[static_cast<std::size_t>(vmIdx)].rangeMin;
            vmInitMax_ = vmStates[static_cast<std::size_t>(vmIdx)].rangeMax;
            return true;
        }
    }

    // Start interactive Brush drag if brush component is configured and pointer is inside a grid
    if (!ecModel_.getComponents("brush").empty() &&
        (!hit || (!hit->ecData.isLegendItem && !hit->ecData.isTimelineControl &&
                  !hit->ecData.isToolboxButton && !hit->ecData.isVisualMapPiece))) {
        for (const auto& g : coordMgr_.grids()) {
            if (g.rect.contain(x, y)) {
                draggingBrush_ = true;
                brushStartX_ = x;
                brushStartY_ = y;
                return true;
            }
        }
    }

    // Start interactive 3D Orbit if a native ECharts-GL 3D scene is present
    if (ecModel_.has3DScene() &&
        (!hit || (!hit->ecData.isLegendItem && !hit->ecData.isTimelineControl &&
                  !hit->ecData.isToolboxButton && !hit->ecData.isVisualMapPiece &&
                  !hit->ecData.isVisualMapHandle && !hit->ecData.isDataZoomHandle))) {
        draggingOrbit3D_ = true;
        orbit3DMoved_ = false;
        orbitStartX_ = x;
        orbitStartY_ = y;
        orbitInitAlpha_ = ecModel_.view3DState().alpha;
        orbitInitBeta_ = ecModel_.view3DState().beta;
        return true;
    }

    // Start interactive Roam pan if geo/graph roam is enabled
    if (ecModel_.isRoamEnabled() &&
        (!hit || (!hit->ecData.isLegendItem && !hit->ecData.isTimelineControl && !hit->ecData.isToolboxButton))) {
        draggingRoam_ = true;
        roamMoved_ = false;
        roamDragStartX_ = x;
        roamDragStartY_ = y;
        roamInitPanX_ = ecModel_.roamState().panX;
        roamInitPanY_ = ecModel_.roamState().panY;
        return true;
    }

    return false;
}

bool ECharts::handlePointerMove(float x, float y) {
    ensurePrepared();

    if (draggingZoomIdx_ >= 0) {
        double deltaPct = 0.0;
        if (draggingZoomVertical_) {
            const float trackH = (std::max)(80.0f, height_ - 96.0f);
            deltaPct = static_cast<double>(dragStartY_ - y) / static_cast<double>(trackH) * 100.0;
        } else {
            const float trackW = (std::max)(80.0f, width_ - 82.0f);
            deltaPct = static_cast<double>(x - dragStartX_) / static_cast<double>(trackW) * 100.0;
        }
        double ns = dragInitStart_;
        double ne = dragInitEnd_;
        if (draggingZoomKind_ == 1) {
            ns = std::clamp(dragInitStart_ + deltaPct, 0.0, ne - 4.0);
        } else if (draggingZoomKind_ == 2) {
            ne = std::clamp(dragInitEnd_ + deltaPct, ns + 4.0, 100.0);
        } else {
            const double span = dragInitEnd_ - dragInitStart_;
            ns = std::clamp(dragInitStart_ + deltaPct, 0.0, 100.0 - span);
            ne = ns + span;
        }
        dispatchAction(Option{{"type", "dataZoom"}, {"dataZoomIndex", draggingZoomIdx_}, {"start", ns}, {"end", ne}});
        return true;
    }

    if (draggingVmIdx_ >= 0) {
        auto vm = ecModel_.getComponent("visualMap", draggingVmIdx_);
        if (vm) {
            const double mn = vm->getNumber("min", 0.0, true);
            const double mx = (std::max)(mn + 1e-6, vm->getNumber("max", 100.0, true));
            const float barLen = draggingVmVertical_
                ? vm->getFloat("itemHeight", 110.0f, true)
                : vm->getFloat("itemWidth", 140.0f, true);
            const double deltaNorm = draggingVmVertical_
                ? static_cast<double>(vmDragStartY_ - y) / static_cast<double>((std::max)(20.0f, barLen))
                : static_cast<double>(x - vmDragStartX_) / static_cast<double>((std::max)(20.0f, barLen));
            const double deltaVal = deltaNorm * (mx - mn);
            double rMin = vmInitMin_;
            double rMax = vmInitMax_;
            if (draggingVmKind_ == 1) {
                rMin = std::clamp(vmInitMin_ + deltaVal, mn, rMax);
            } else {
                rMax = std::clamp(vmInitMax_ + deltaVal, rMin, mx);
            }
            dispatchAction(Option{{"type", "selectDataRange"},
                                  {"visualMapIndex", draggingVmIdx_},
                                  {"selected", Option::array({rMin, rMax})}});
        }
        return true;
    }

    if (draggingBrush_) {
        dispatchAction(Option{
            {"type", "brush"},
            {"areas", Option::array({{
                {"brushType", "rect"},
                {"range", {{brushStartX_, x}, {brushStartY_, y}}}
            }})}
        });
        return true;
    }

    if (draggingOrbit3D_) {
        const float dx = x - orbitStartX_;
        const float dy = y - orbitStartY_;
        if (std::hypot(dx, dy) > 2.0f) {
            orbit3DMoved_ = true;
            auto& v3 = ecModel_.view3DState();
            v3.beta = orbitInitBeta_ + dx * 0.45f;
            v3.alpha = std::clamp(orbitInitAlpha_ + dy * 0.35f, v3.minAlpha, v3.maxAlpha);
            v3.initialized = true;
            sceneDirty_ = true;
            EventParams ep;
            ep.type = "view3dchange";
            emitEvent("view3dchange", ep);
        }
        return true;
    }

    if (draggingRoam_) {
        const float dx = x - roamDragStartX_, dy = y - roamDragStartY_;
        if (!roamMoved_ && dx * dx + dy * dy < 4.0f) return true;
        roamMoved_ = true;
        hovered_.reset();
        ecModel_.roamState().panX = roamInitPanX_ + dx;
        ecModel_.roamState().panY = roamInitPanY_ + dy;
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "georoam";
        emitEvent("georoam", ep);
        return true;
    }

    auto next = hitTest(x, y);
    // ECharts trigger: "axis" snaps to the nearest X category/datum anywhere inside a cartesian grid
    if (!next) {
        const auto tip = ecModel_.getComponent("tooltip", 0);
        const bool axisTrigger = tip && tip->getBool("show", true, true) &&
                                 tip->getString("trigger", "item", true) == "axis";
        if (axisTrigger) {
            for (const auto& grid : coordMgr_.grids()) {
                if (!grid.rect.contain(x, y)) continue;
                for (const auto& s : ecModel_.series()) {
                    if (!s->visible || s->coordinateSystem() != "cartesian2d") continue;
                    auto cart = coordMgr_.getCartesian(s->xAxisIndex(), s->yAxisIndex());
                    if (!cart || cart->gridIndex != grid.index || !cart->xAxis) continue;
                    int bestIdx = -1;
                    float bestDist = 1e9f;
                    for (std::size_t i = 0; i < s->data().count(); ++i) {
                        const auto& it = s->data().item(i);
                        if (it.filteredOut) continue;
                        const double xv = it.values.size() >= 2 ? it.values[0] : static_cast<double>(i);
                        const float px = cart->xAxis->dataToCoord(xv);
                        const float d = std::abs(px - x);
                        if (d < bestDist) {
                            bestDist = d;
                            bestIdx = static_cast<int>(i);
                        }
                    }
                    if (bestIdx >= 0) {
                        const auto& it = s->data().item(static_cast<std::size_t>(bestIdx));
                        HoverInfo info;
                        info.seriesIndex = s->seriesIndex();
                        info.dataIndex = bestIdx;
                        info.id = it.id;
                        info.name = it.name;
                        info.seriesName = s->name();
                        info.value = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                        info.pointerX = x;
                        info.pointerY = y;
                        next = info;
                        break;
                    }
                }
                if (next) break;
            }
        }
    }
    const bool changed = next.has_value() != hovered_.has_value() ||
        (next && hovered_ &&
         (next->id != hovered_->id || next->seriesName != hovered_->seriesName ||
          next->value != hovered_->value));
    const bool movedWhileHovered = next.has_value() && hovered_.has_value() &&
        (std::abs(next->pointerX - hovered_->pointerX) > 0.5f ||
         std::abs(next->pointerY - hovered_->pointerY) > 0.5f);

    if (changed || movedWhileHovered) {
        hovered_ = std::move(next);
        sceneDirty_ = true;
        if (changed && hovered_) {
            EventParams ep{"mouseover", hovered_->seriesIndex, hovered_->dataIndex,
                           hovered_->id, hovered_->name, hovered_->seriesName, hovered_->value};
            emitEvent("mouseover", ep);
        } else if (changed && !hovered_) {
            EventParams ep;
            ep.type = "mouseout";
            emitEvent("mouseout", ep);
        }
        return true;
    }
    return false;
}

bool ECharts::handlePointerUp(float x, float y) {
    if (draggingZoomIdx_ >= 0) {
        draggingZoomIdx_ = -1;
        draggingZoomKind_ = 0;
        draggingZoomVertical_ = false;
        return true;
    }
    if (draggingVmIdx_ >= 0) {
        draggingVmIdx_ = -1;
        draggingVmKind_ = 0;
        return true;
    }
    if (draggingBrush_) {
        draggingBrush_ = false;
        return true;
    }
    if (draggingOrbit3D_) {
        const bool wasDrag = orbit3DMoved_;
        draggingOrbit3D_ = false;
        orbit3DMoved_ = false;
        if (wasDrag) return true;
    }
    if (draggingRoam_) {
        draggingRoam_ = false;
        if (roamMoved_) return true;
    }
    ensurePrepared();
    zr::Displayable* hit = storage_.pick(x, y);
    if (!hit) return false;

    if (hit->ecData.isLegendItem && !hit->ecData.legendName.empty()) {
        dispatchAction(Option{{"type", "legendToggleSelect"}, {"name", hit->ecData.legendName}});
        return true;
    }
    if (hit->ecData.isLegendScrollBtn) {
        dispatchAction(Option{{"type", "legendScroll"},
                              {"scrollDataIndex", (std::max)(0, ecModel_.legendScrollIndex() + hit->ecData.legendScrollDelta)}});
        return true;
    }
    if (hit->ecData.isTimelineControl) {
        if (hit->ecData.timelineAction == "play") {
            dispatchAction(Option{{"type", "timelinePlayChange"}, {"playState", !timelinePlaying_}});
        } else if (hit->ecData.timelineAction == "prev") {
            dispatchAction(Option{{"type", "timelineChange"}, {"currentIndex", optionManager_.timelineIndex() - 1}});
        } else if (hit->ecData.timelineAction == "next") {
            dispatchAction(Option{{"type", "timelineChange"}, {"currentIndex", optionManager_.timelineIndex() + 1}});
        } else if (hit->ecData.timelineAction == "goto") {
            dispatchAction(Option{{"type", "timelineChange"}, {"currentIndex", hit->ecData.timelineIndex}});
        }
        return true;
    }
    if (hit->ecData.isToolboxButton) {
        const auto& f = hit->ecData.toolboxFeature;
        if (f == "restore") {
            dispatchAction(Option{{"type", "restore"}});
        } else if (f == "dataView") {
            ecModel_.setDataViewVisible(!ecModel_.dataViewVisible());
            sceneDirty_ = true;
        } else if (f.rfind("magicType:", 0) == 0) {
            dispatchAction(Option{{"type", "magicType"}, {"currentType", f.substr(10)}});
        } else if (f == "saveAsImage") {
            EventParams ep;
            ep.type = "saveasimage";
            emitEvent("saveasimage", ep);
        }
        return true;
    }
    if (hit->ecData.isVisualMapPiece) {
        dispatchAction(Option{{"type", "selectDataRange"},
                              {"visualMapIndex", hit->ecData.componentIndex},
                              {"pieceIndex", hit->ecData.dataIndex}});
        return true;
    }
    if (hit->ecData.isTreemapBreadcrumb) {
        dispatchAction(Option{{"type", "treemapRootToNode"},
                              {"seriesIndex", hit->ecData.seriesIndex},
                              {"targetNodeId", hit->ecData.dataId}});
        return true;
    }
    if (hit->ecData.isTreemapDrillable) {
        dispatchAction(Option{{"type", "treemapRootToNode"},
                              {"seriesIndex", hit->ecData.seriesIndex},
                              {"targetNodeId", hit->ecData.dataId}});
        EventParams ep{"click", hit->ecData.seriesIndex, hit->ecData.dataIndex,
                       hit->ecData.dataId, hit->ecData.dataName, hit->ecData.seriesName, hit->ecData.value};
        emitEvent("click", ep);
        return true;
    }
    if (hit->ecData.isSunburstBack) {
        dispatchAction(Option{{"type", "sunburstRootToNode"},
                              {"seriesIndex", hit->ecData.seriesIndex},
                              {"targetNodeId", hit->ecData.dataId}});
        return true;
    }
    if (hit->ecData.isSunburstDrillable) {
        dispatchAction(Option{{"type", "sunburstRootToNode"},
                              {"seriesIndex", hit->ecData.seriesIndex},
                              {"targetNodeId", hit->ecData.dataId}});
        EventParams ep{"click", hit->ecData.seriesIndex, hit->ecData.dataIndex,
                       hit->ecData.dataId, hit->ecData.dataName, hit->ecData.seriesName, hit->ecData.value};
        emitEvent("click", ep);
        return true;
    }
    if (hit->ecData.isTreeCollapsible) {
        dispatchAction(Option{{"type", "treeExpandAndCollapse"},
                              {"seriesIndex", hit->ecData.seriesIndex},
                              {"dataId", hit->ecData.dataId},
                              {"collapsed", !hit->ecData.treeNodeCollapsed}});
        EventParams ep{"click", hit->ecData.seriesIndex, hit->ecData.dataIndex,
                       hit->ecData.dataId, hit->ecData.dataName, hit->ecData.seriesName, hit->ecData.value};
        emitEvent("click", ep);
        return true;
    }
    if (hit->ecData.isPieSlice) {
        if (auto s = ecModel_.getSeriesByIndex(hit->ecData.seriesIndex)) {
            bool selEnabled = false;
            if (const auto* sm = s->getRaw("selectedMode", true)) {
                selEnabled = (sm->is_boolean() && sm->get<bool>()) ||
                             (sm->is_string() && (*sm == "single" || *sm == "multiple"));
            }
            if (selEnabled) {
                dispatchAction(Option{{"type", "pieToggleSelect"},
                                      {"seriesIndex", hit->ecData.seriesIndex},
                                      {"id", hit->ecData.dataId}});
            }
        }
    }
    if (hit->ecData.hasDatum) {
        EventParams ep{"click", hit->ecData.seriesIndex, hit->ecData.dataIndex,
                       hit->ecData.dataId, hit->ecData.dataName, hit->ecData.seriesName, hit->ecData.value};
        emitEvent("click", ep);
        return false; // Let host widget also process selection if desired
    }
    return false;
}

bool ECharts::handlePointerLeave() {
    draggingZoomIdx_ = -1;
    draggingZoomKind_ = 0;
    draggingZoomVertical_ = false;
    draggingVmIdx_ = -1;
    draggingVmKind_ = 0;
    draggingBrush_ = false;
    draggingRoam_ = false;
    draggingOrbit3D_ = false;
    orbit3DMoved_ = false;
    if (!hovered_.has_value()) return false;
    hovered_.reset();
    sceneDirty_ = true;
    return true;
}

bool ECharts::handleWheel(float x, float y, float deltaY) {
    if (!std::isfinite(deltaY) || deltaY == 0.0f) return false;
    ensurePrepared();
    const auto& dzComps = ecModel_.getComponents("dataZoom");
    auto& windows = ecModel_.zoomWindows();
    for (std::size_t i = 0; i < dzComps.size() && i < windows.size(); ++i) {
        if (dzComps[i]->getString("type", "slider", true) != "inside" && dzComps.size() > 1) continue;
        const double span = windows[i].end - windows[i].start;
        const double center = (windows[i].start + windows[i].end) * 0.5;
        const double factor = deltaY > 0.0f ? 1.15 : 0.87;
        const double nextSpan = std::clamp(span * factor, 5.0, 100.0);
        const double ns = std::clamp(center - nextSpan * 0.5, 0.0, 100.0 - nextSpan);
        const double ne = ns + nextSpan;
        dispatchAction(Option{{"type", "dataZoom"}, {"dataZoomIndex", static_cast<int>(i)}, {"start", ns}, {"end", ne}});
        return true;
    }
    if (ecModel_.has3DScene()) {
        auto& v3 = ecModel_.view3DState();
        const float factor = deltaY > 0.0f ? 1.12f : 0.89f;
        if (v3.orthographic) {
            v3.orthographicSize = std::clamp(v3.orthographicSize * factor, 30.0f, 320.0f);
        } else {
            v3.distance = std::clamp(v3.distance * factor, v3.minDistance, v3.maxDistance);
        }
        v3.initialized = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "view3dchange";
        ep.value = static_cast<double>(v3.orthographic ? v3.orthographicSize : v3.distance);
        emitEvent("view3dchange", ep);
        return true;
    }
    if (ecModel_.isRoamEnabled()) {
        const float factor = deltaY > 0.0f ? 0.88f : 1.14f;
        auto& roam = ecModel_.roamState();
        const float zoom = std::clamp(roam.zoom * factor, 0.25f, 8.0f);
        if (zoom == roam.zoom) return false;
        if (!coordMgr_.geos().empty()) {
            // Geographic points scale about the plot center plus pan. Offset
            // the pan by the actual (possibly clamped) change at the pointer.
            const auto& rect = coordMgr_.geos().front().rect;
            if (!std::isfinite(x) || !std::isfinite(y) || !(roam.zoom > 0)) return false;
            const float shift = 1.0f - zoom / roam.zoom;
            const float dx = (x - rect.cx() - roam.panX) * shift;
            const float dy = (y - rect.cy() - roam.panY) * shift;
            roam.panX += dx;
            roam.panY += dy;
            if (draggingRoam_) {
                roamInitPanX_ += dx;
                roamInitPanY_ += dy;
            }
            hovered_.reset();
        }
        roam.zoom = zoom;
        modelDirty_ = true;
        sceneDirty_ = true;
        EventParams ep;
        ep.type = "georoam";
        ep.value = static_cast<double>(ecModel_.roamState().zoom);
        emitEvent("georoam", ep);
        return true;
    }
    return false;
}

void ECharts::paint(::gcanvas::Context& context) {
    ensurePrepared();
    zr::GCanvasRasterCache cache;
    cache.context = gcanvasRasterContext_;
    cache.slots = std::move(gcanvasRasterSlots_);
    zr::paintToGCanvas(storage_, context, width_, height_, ecModel_.backgroundColor(), &cache);
    gcanvasRasterContext_ = cache.context;
    gcanvasRasterSlots_ = std::move(cache.slots);
}

void ECharts::paint(gUIkits::RenderCommandList& commands) {
    ensurePrepared();
    zr::paintToGuiKits(storage_, commands, width_, height_, ecModel_.backgroundColor());
}

std::string ECharts::toSvg() {
    ensurePrepared();
    return zr::paintToSvg(storage_, width_, height_, ecModel_.backgroundColor());
}

const std::vector<LegendItemInfo>& ECharts::legendItems() {
    ensurePrepared();
    return legendItems_;
}

std::string ECharts::ariaLabel() {
    ensurePrepared();
    return ecModel_.generateAriaLabel();
}

} // namespace gChart
