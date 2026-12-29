#include "gChart/coord/coordinate_system.h"
#include "gChart/util/layout.h"
#include "gChart/util/number.h"

#include <algorithm>
#include <cmath>

namespace gChart {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

AxisType parseAxisType(const std::string& s, AxisType fallback) {
    if (s == "value") return AxisType::Value;
    if (s == "category") return AxisType::Category;
    if (s == "log") return AxisType::Log;
    if (s == "time") return AxisType::Time;
    return fallback;
}

std::string jsonToLabel(const Option& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) return std::to_string(v.get<double>());
    if (v.is_object() && v.contains("value")) return jsonToLabel(v["value"]);
    return {};
}

std::vector<AxisBreak> parseAxisBreaks(const ComponentModel* am) {
    std::vector<AxisBreak> out;
    if (!am) return out;
    const auto* raw = am->getRaw("breaks", true);
    if (!raw || !raw->is_array()) return out;
    for (const auto& b : *raw) {
        if (!b.is_object()) continue;
        auto s = b.contains("start") ? util::tryToNumber(b["start"]) : std::nullopt;
        auto e = b.contains("end") ? util::tryToNumber(b["end"]) : std::nullopt;
        if (!s || !e) continue;
        AxisBreak ab;
        ab.start = *s;
        ab.end = *e;
        ab.isExpanded = b.value("isExpanded", false);
        if (b.contains("gap")) {
            if (b["gap"].is_string()) {
                const std::string gs = b["gap"].get<std::string>();
                if (!gs.empty() && gs.back() == '%') {
                    ab.gapIsPercent = true;
                    ab.gap = std::atof(gs.c_str());
                } else {
                    ab.gap = std::atof(gs.c_str());
                }
            } else if (auto gn = util::tryToNumber(b["gap"])) {
                ab.gap = *gn;
            }
        }
        out.push_back(ab);
    }
    return out;
}

// Howard Hinnant's civil date <-> days since 1970-01-01 (exact, leap-year accurate)
int civilToEpochDay(int y, int m, int d) {
    y -= (m <= 2) ? 1 : 0;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (static_cast<unsigned>(m) + (m > 2 ? -3 : 9)) + 2) / 5 +
                         static_cast<unsigned>(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

void epochDayToCivil(int z, int& y, int& m, int& d) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp + (mp < 10 ? 3 : -9));
    y += (m <= 2) ? 1 : 0;
}

int daysInMonth(int y, int m) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 30;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return kDays[m - 1];
}

struct MatrixNodeTemp {
    std::string value;
    std::vector<MatrixNodeTemp> children;
    int leafStart = 0;
    int leafSpan = 1;
    int depth = 0;
};

MatrixNodeTemp parseMatrixNode(const Option& item, int depth) {
    MatrixNodeTemp node;
    node.depth = depth;
    if (item.is_string()) {
        node.value = item.get<std::string>();
    } else if (item.is_number_integer()) {
        node.value = std::to_string(item.get<long long>());
    } else if (item.is_number()) {
        node.value = std::to_string(item.get<double>());
    } else if (item.is_object()) {
        if (item.contains("value")) node.value = jsonToLabel(item["value"]);
        if (item.contains("children") && item["children"].is_array()) {
            for (const auto& ch : item["children"]) {
                node.children.push_back(parseMatrixNode(ch, depth + 1));
            }
        }
    }
    return node;
}

void layoutMatrixTree(MatrixNodeTemp& node, int& nextLeaf, int& maxDepth,
                      std::vector<std::string>& leafNames) {
    maxDepth = (std::max)(maxDepth, node.depth);
    if (node.children.empty()) {
        node.leafStart = nextLeaf++;
        node.leafSpan = 1;
        leafNames.push_back(node.value);
    } else {
        node.leafStart = nextLeaf;
        int span = 0;
        for (auto& ch : node.children) {
            layoutMatrixTree(ch, nextLeaf, maxDepth, leafNames);
            span += ch.leafSpan;
        }
        node.leafSpan = (std::max)(1, span);
    }
}

void flattenMatrixHeaders(const MatrixNodeTemp& node, std::vector<MatrixHeaderCell>& out) {
    MatrixHeaderCell cell;
    cell.value = node.value;
    cell.level = node.depth;
    cell.leafStart = node.leafStart;
    cell.leafSpan = node.leafSpan;
    out.push_back(std::move(cell));
    for (const auto& ch : node.children) {
        flattenMatrixHeaders(ch, out);
    }
}

} // namespace

float Axis::dataToCoord(double val) const {
    if (!scale_) return extent_.first;
    const float r0 = inverse ? extent_.second : extent_.first;
    const float r1 = inverse ? extent_.first : extent_.second;

    if (onBand && scale_->type() == AxisType::Category) {
        const auto* ord = static_cast<const OrdinalScale*>(scale_.get());
        const double lo = ord->min();
        const double hi = ord->max();
        const double count = (std::max)(1.0, hi - lo + 1.0);
        const double t = (val - lo + 0.5) / count;
        return static_cast<float>(r0 + t * (r1 - r0));
    }

    const double norm = scale_->normalize(val);
    return static_cast<float>(r0 + norm * (r1 - r0));
}

double Axis::coordToData(float coord) const {
    if (!scale_) return 0.0;
    const float r0 = inverse ? extent_.second : extent_.first;
    const float r1 = inverse ? extent_.first : extent_.second;
    const float span = r1 - r0;
    if (std::abs(span) < 1e-6f) return scale_->min();
    const double t = static_cast<double>(coord - r0) / static_cast<double>(span);
    if (onBand && scale_->type() == AxisType::Category) {
        const double count = (std::max)(1.0, scale_->max() - scale_->min() + 1.0);
        return scale_->min() + t * count - 0.5;
    }
    return scale_->scale(t);
}

float Axis::getBandWidth() const {
    const float pixelSpan = std::abs(extent_.second - extent_.first);
    if (!scale_ || scale_->type() != AxisType::Category) return pixelSpan;
    const double count = (std::max)(1.0, scale_->max() - scale_->min() + (onBand ? 1.0 : 0.0));
    return static_cast<float>(pixelSpan / count);
}

std::vector<Axis::TickCoord> Axis::getTicksCoords() const {
    std::vector<TickCoord> out;
    if (!scale_) return out;
    const auto ticks = scale_->getTicks();
    out.reserve(ticks.size());
    for (const auto& t : ticks) {
        out.push_back({t.value, dataToCoord(t.value), t.label});
    }
    return out;
}

zr::Vec2 PolarCoord::dataToPoint(double radiusVal, double angleVal) const {
    const float rad = radiusAxis ? radiusAxis->dataToCoord(radiusVal) : r0;
    const float ang = angleAxis ? angleAxis->dataToCoord(angleVal) : startAngle;
    return {cx + rad * std::cos(ang), cy + rad * std::sin(ang)};
}

float RadarCoord::indicatorAngle(std::size_t idx) const {
    if (indicators.empty()) return startAngle;
    // Counter-clockwise from startAngle (matches ECharts radar default)
    return startAngle - kTwoPi * static_cast<float>(idx) / static_cast<float>(indicators.size());
}

zr::Vec2 RadarCoord::dataToPoint(std::size_t idx, double val) const {
    if (idx >= indicators.size()) return {cx, cy};
    const auto& ind = indicators[idx];
    const double span = ind.max - ind.min;
    const double ratio = std::abs(span) > 1e-9 ? std::clamp((val - ind.min) / span, 0.0, 1.2) : 0.0;
    const float a = indicatorAngle(idx);
    const float dist = static_cast<float>(ratio) * radius;
    return {cx + dist * std::cos(a), cy + dist * std::sin(a)};
}

zr::Vec2 GeoCoord::dataToPoint(double lonDeg, double latDeg) const {
    const zr::Vec2 p = useMercator
        ? util::projectMercator(lonDeg, latDeg)
        : util::projectEquirectangular(lonDeg, latDeg, aspectScale);
    return {offset.x + (p.x - projMin.x) * scale, offset.y + (p.y - projMin.y) * scale};
}

std::optional<zr::Vec2> GeoCoord::regionToPoint(const std::string& name) const {
    if (name.empty()) return std::nullopt;
    // An exact match wins if the map also contains the short form.
    for (const auto& region : regions)
        if (region.name == name) return region.centroid;
    for (const auto& region : regions)
        if (util::matchGeoRegionName(region.name, name)) return region.centroid;
    return std::nullopt;
}

std::optional<zr::Vec2> GeoCoord::pointToData(zr::Vec2 point) const {
    if (regions.empty() || !(scale > 0) || !std::isfinite(scale)) return std::nullopt;
    // offset and scale already include the configured center, zoom and live pan.
    const double x = projMin.x + (static_cast<double>(point.x) - offset.x) / scale;
    const double y = projMin.y + (static_cast<double>(point.y) - offset.y) / scale;
    if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
    if (useMercator) {
        constexpr double degrees = 180.0 / 3.14159265358979323846;
        return zr::Vec2{static_cast<float>(x * degrees), static_cast<float>(-std::atan(std::sinh(y)) * degrees)};
    }
    if (!(aspectScale > 0)) return std::nullopt;
    return zr::Vec2{static_cast<float>(x / aspectScale), static_cast<float>(-y)};
}

void GeoCoord::buildFromMapData(const util::GeoMapData& mapData, const zr::BoundingRect& targetRect) {
    rect = targetRect;
    regions.clear();
    if (mapData.regions.empty()) return;

    auto proj = [&](double lon, double lat) -> zr::Vec2 {
        return useMercator
            ? util::projectMercator(lon, lat)
            : util::projectEquirectangular(lon, lat, aspectScale);
    };

    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const auto& r : mapData.regions) {
        for (const auto& poly : r.polygons) {
            for (const auto& pt : poly) {
                const zr::Vec2 mp = proj(pt.x, pt.y);
                minX = (std::min)(minX, mp.x);
                maxX = (std::max)(maxX, mp.x);
                minY = (std::min)(minY, mp.y);
                maxY = (std::max)(maxY, mp.y);
            }
        }
    }
    if (maxX <= minX || maxY <= minY) return;
    projMin = {minX, minY};
    projMax = {maxX, maxY};
    const float pw = maxX - minX;
    const float ph = maxY - minY;
    const float pad = 12.0f;
    const float availW = (std::max)(20.0f, targetRect.width - pad * 2.0f);
    const float availH = (std::max)(20.0f, targetRect.height - pad * 2.0f);
    scale = (std::min)(availW / pw, availH / ph);
    offset = {
        targetRect.x + (targetRect.width - pw * scale) * 0.5f,
        targetRect.y + (targetRect.height - ph * scale) * 0.5f
    };

    for (const auto& r : mapData.regions) {
        ProjectedRegion pr;
        pr.name = r.name;
        for (const auto& poly : r.polygons) {
            std::vector<zr::Vec2> projected;
            projected.reserve(poly.size());
            for (const auto& pt : poly) {
                projected.push_back(dataToPoint(pt.x, pt.y));
            }
            if (projected.size() >= 3) {
                pr.polygons.push_back(std::move(projected));
            }
        }
        pr.centroid = dataToPoint(r.centroid.x, r.centroid.y);
        if (!pr.polygons.empty()) {
            regions.push_back(std::move(pr));
        }
    }
}

void CoordinateSystemManager::create(GlobalModel& ecModel, float viewWidth, float viewHeight) {
    grids_.clear();
    xAxes_.clear();
    yAxes_.clear();
    polars_.clear();
    radars_.clear();
    geos_.clear();
    singleAxes_.clear();
    parallels_.clear();
    calendars_.clear();
    matrices_.clear();

    createCartesian(ecModel, viewWidth, viewHeight);
    createPolar(ecModel, viewWidth, viewHeight);
    createRadar(ecModel, viewWidth, viewHeight);
    createGeo(ecModel, viewWidth, viewHeight);
    createSingleAxis(ecModel, viewWidth, viewHeight);
    createParallel(ecModel, viewWidth, viewHeight);
    createCalendar(ecModel, viewWidth, viewHeight);
    createMatrix(ecModel, viewWidth, viewHeight);
}

void CoordinateSystemManager::createCartesian(GlobalModel& ecModel, float w, float h) {
    const auto& gridModels = ecModel.getComponents("grid");
    if (gridModels.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        ecModel.getComponent("title", 0)->getBool("show", true, true) &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const auto legComp = ecModel.getComponent("legend", 0);
    const bool hasLegend = legComp && legComp->getBool("show", true, true);
    const bool legVertical = hasLegend && legComp->getString("orient", "horizontal", true) == "vertical";
    const bool legOnRight = legVertical && (legComp->has("right", true) || legComp->getString("left", "", true) == "right");
    const bool legOnLeft = legVertical && !legOnRight;
    const bool legOnBottom = hasLegend && !legVertical &&
        (legComp->has("bottom", true) || legComp->getString("top", "", true) == "bottom");
    const bool legOnTop = hasLegend && !legVertical && !legOnBottom;
    const bool hasSliderZoom = std::any_of(
        ecModel.getComponents("dataZoom").begin(),
        ecModel.getComponents("dataZoom").end(),
        [](const auto& dz) { return dz->getString("type", "slider", true) == "slider"; });
    const bool hasTimeline = !ecModel.getComponents("timeline").empty() &&
        ecModel.getComponent("timeline", 0)->getBool("show", true, true);

    // Compute default grid margins mirroring ECharts 6.1.0 defaults (including vertical/bottom legend avoidance)
    const float defaultLeft = legOnLeft ? 116.0f : 58.0f;
    const float defaultRight = legOnRight ? 108.0f : 24.0f;
    const float defaultTop = (hasTitle ? 48.0f : 24.0f) + (legOnTop ? 28.0f : 0.0f);
    const float defaultBottom = 44.0f + (legOnBottom ? 26.0f : 0.0f) + (hasSliderZoom ? 32.0f : 0.0f) + (hasTimeline ? 42.0f : 0.0f);

    for (std::size_t i = 0; i < gridModels.size(); ++i) {
        const auto& gm = gridModels[i];
        util::BoxLayoutParams lp;
        lp.left = gm->has("left", true) ? *gm->getRaw("left", true) : Option(defaultLeft);
        lp.right = gm->has("right", true) ? *gm->getRaw("right", true) : Option(defaultRight);
        lp.top = gm->has("top", true) ? *gm->getRaw("top", true) : Option(defaultTop);
        lp.bottom = gm->has("bottom", true) ? *gm->getRaw("bottom", true) : Option(defaultBottom);
        if (gm->has("width", true)) lp.width = *gm->getRaw("width", true);
        if (gm->has("height", true)) lp.height = *gm->getRaw("height", true);

        CartesianGrid cg;
        cg.index = static_cast<int>(i);
        cg.model = gm;
        cg.rect = util::getLayoutRect(lp, w, h);
        if (cg.rect.width < 24.0f) cg.rect.width = 24.0f;
        if (cg.rect.height < 24.0f) cg.rect.height = 24.0f;
        grids_.push_back(cg);
    }

    auto buildAxis = [&](const std::shared_ptr<ComponentModel>& am, const std::string& dim, int idx) {
        const int gIdx = std::clamp(am->getInt("gridIndex", 0, true), 0,
                                    static_cast<int>(grids_.size()) - 1);
        const auto& gridRect = grids_[static_cast<std::size_t>(gIdx)].rect;

        AxisType defaultType = (dim == "x") ? AxisType::Category : AxisType::Value;
        const bool hasExplicitData = am->has("data", true) && am->getRaw("data", true)->is_array();
        if (hasExplicitData) defaultType = AxisType::Category;
        else if (dim == "x" && !am->has("type", true)) {
            // If all cartesian series on this xAxis have numeric x data (e.g. scatter), infer value axis
            bool allNumericScatter = false;
            for (const auto& s : ecModel.series()) {
                if (!s->visible || s->coordinateSystem() != "cartesian2d" || s->xAxisIndex() != idx) continue;
                if (s->subType() == "scatter" || s->subType() == "effectScatter") {
                    allNumericScatter = true;
                } else {
                    allNumericScatter = false;
                    break;
                }
            }
            if (allNumericScatter) defaultType = AxisType::Value;
        }

        const AxisType aType = parseAxisType(am->getString("type", "", true), defaultType);
        std::shared_ptr<Scale> scale;
        if (aType == AxisType::Category) {
            auto meta = std::make_shared<OrdinalMeta>();
            if (hasExplicitData) {
                for (const auto& el : *am->getRaw("data", true)) {
                    meta->parseAndCollect(jsonToLabel(el));
                }
            } else {
                // Infer categories from series data
                for (const auto& s : ecModel.series()) {
                    if (!s->visible || s->coordinateSystem() != "cartesian2d") continue;
                    const int sAxisIdx = (dim == "x") ? s->xAxisIndex() : s->yAxisIndex();
                    if (sAxisIdx != idx) continue;
                    for (const auto& it : s->data().items()) {
                        const std::string cat = (dim == "x") ? it.dimString(0) : it.dimString(1);
                        if (!cat.empty()) meta->parseAndCollect(cat);
                    }
                }
            }
            // ECharts Bar Race realtimeSort: dynamically reorder categories descending by bar value
            std::shared_ptr<SeriesModel> sortSeries;
            for (const auto& s : ecModel.series()) {
                if (!s->visible || s->coordinateSystem() != "cartesian2d" || s->subType() != "bar") continue;
                const int sAxisIdx = (dim == "x") ? s->xAxisIndex() : s->yAxisIndex();
                if (sAxisIdx == idx && s->getBool("realtimeSort", false, true)) {
                    sortSeries = s;
                    break;
                }
            }
            if (sortSeries && meta->size() > 1) {
                const std::size_t nCat = meta->size();
                std::vector<double> scores(nCat, -1e300);
                // In SeriesData, 1D bar data stores [categoryIdx, barValue] for both vertical & horizontal bars
                for (std::size_t i = 0; i < sortSeries->data().count(); ++i) {
                    const auto& it = sortSeries->data().item(i);
                    if (it.filteredOut) continue;
                    std::size_t cIdx = i;
                    if (it.values.size() >= 2 && std::isfinite(it.values[0])) {
                        cIdx = static_cast<std::size_t>(std::llround(it.values[0]));
                    }
                    const double v = it.values.size() >= 2 ? it.values[1] : it.primaryValue();
                    if (cIdx < nCat && std::isfinite(v)) scores[cIdx] = v;
                }
                std::vector<std::size_t> order(nCat);
                for (std::size_t i = 0; i < nCat; ++i) order[i] = i;
                std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                    return scores[a] > scores[b];
                });
                std::vector<std::size_t> oldToNew(nCat, 0);
                auto sortedMeta = std::make_shared<OrdinalMeta>();
                for (std::size_t newIdx = 0; newIdx < nCat; ++newIdx) {
                    oldToNew[order[newIdx]] = newIdx;
                    sortedMeta->parseAndCollect(meta->categories()[order[newIdx]]);
                }
                meta = std::move(sortedMeta);
                for (auto& s : ecModel.series()) {
                    if (s->coordinateSystem() != "cartesian2d") continue;
                    const int sAxisIdx = (dim == "x") ? s->xAxisIndex() : s->yAxisIndex();
                    if (sAxisIdx != idx) continue;
                    for (std::size_t i = 0; i < s->data().count(); ++i) {
                        auto& it = s->data().item(i);
                        if (it.values.size() >= 2 && std::isfinite(it.values[0])) {
                            const auto oi = static_cast<std::size_t>(std::llround(it.values[0]));
                            if (oi < nCat) it.values[0] = static_cast<double>(oldToNew[oi]);
                        }
                    }
                }
            }
            scale = std::make_shared<OrdinalScale>(meta);
        } else if (aType == AxisType::Log) {
            scale = std::make_shared<LogScale>(am->getNumber("logBase", 10.0, true));
        } else if (aType == AxisType::Time) {
            scale = std::make_shared<TimeScale>();
        } else {
            scale = std::make_shared<IntervalScale>();
        }

        const std::pair<float, float> pixelExtent = (dim == "x")
            ? std::make_pair(gridRect.x, gridRect.right())
            : std::make_pair(gridRect.bottom(), gridRect.y);

        auto axis = std::make_shared<Axis>(dim, scale, pixelExtent);
        axis->axisIndex = idx;
        axis->gridIndex = gIdx;
        axis->model = am;
        axis->inverse = am->getBool("inverse", false, true);
        axis->position = am->getString("position", dim == "x" ? "bottom" : "left", true);

        // boundaryGap defaults to true for category axes unless explicitly false
        if (aType == AxisType::Category) {
            axis->onBand = am->getBool("boundaryGap", true, true);
        } else {
            axis->onBand = false;
        }

        // Compute data extent from bound series
        const std::size_t dimIdx = (dim == "x") ? 0 : 1;
        bool includeZero = false;
        if (aType != AxisType::Category) {
            for (const auto& s : ecModel.series()) {
                if (!s->visible || s->coordinateSystem() != "cartesian2d") continue;
                const int sAxisIdx = (dim == "x") ? s->xAxisIndex() : s->yAxisIndex();
                if (sAxisIdx != idx) continue;

                const auto& st = s->subType();
                if ((st == "bar" || st == "pictorialBar" || st == "line") && dim == "y") {
                    if (st == "bar" || st == "pictorialBar" || s->has("areaStyle", true)) includeZero = true;
                }
                if ((st == "bar" || st == "pictorialBar") && dim == "x") {
                    // Horizontal bar chart
                    auto ya = ecModel.getComponent("yAxis", s->yAxisIndex());
                    if (ya && ya->getString("type", "", true) == "category") includeZero = true;
                }

                if (st == "boxplot" || st == "candlestick" || st == "k" || st == "ohlc") {
                    const bool isCandle = (st == "candlestick" || st == "k" || st == "ohlc");
                    auto yaComp = ecModel.getComponent("yAxis", s->yAxisIndex());
                    const bool horizLayout = (s->getString("layout", "", true) == "horizontal") ||
                        (yaComp && (yaComp->getString("type", "", true) == "category" ||
                                    yaComp->getString("type", "", true) == "time" ||
                                    yaComp->has("data", true)));
                    const bool isValDim = (dim == "y" && !horizLayout) || (dim == "x" && horizLayout);
                    if (isValDim) {
                        // Respect active xAxis dataZoom window when rescaling stock price Y-axis (scale: true)
                        std::size_t iStart = 0, iEnd = s->data().count();
                        if (isCandle && am->getBool("scale", false, true) && !horizLayout && iEnd > 2) {
                            const auto& dzComps = ecModel.getComponents("dataZoom");
                            const auto& dzWins = ecModel.zoomWindows();
                            for (std::size_t zi = 0; zi < dzComps.size() && zi < dzWins.size(); ++zi) {
                                if (dzComps[zi]->has("yAxisIndex", true) && !dzComps[zi]->has("xAxisIndex", true)) continue;
                                const double zs = std::clamp(dzWins[zi].start, 0.0, 100.0) * 0.01;
                                const double ze = std::clamp(dzWins[zi].end, 0.0, 100.0) * 0.01;
                                if (ze > zs && (zs > 0.001 || ze < 0.999)) {
                                    iStart = static_cast<std::size_t>(std::floor(zs * static_cast<double>(iEnd)));
                                    iEnd = (std::min)(iEnd, static_cast<std::size_t>(std::ceil(ze * static_cast<double>(iEnd))) + 1);
                                }
                            }
                        }
                        for (std::size_t ii = iStart; ii < iEnd && ii < s->data().count(); ++ii) {
                            const auto& it = s->data().item(ii);
                            if (it.filteredOut) continue;
                            // 5-tuple [x/date, o, c, l, h] skips col 0; 4-tuple [o, c, l, h] starts at col 0
                            const std::size_t startCol = (isCandle && it.values.size() >= 5) ? 1 : 0;
                            const std::size_t endCol = isCandle ? (std::min)(it.values.size(), startCol + 4) : it.values.size();
                            for (std::size_t c = startCol; c < endCol; ++c) {
                                if (std::isfinite(it.values[c])) scale->unionExtent(it.values[c], it.values[c]);
                            }
                        }
                    } else {
                        for (std::size_t ii = 0; ii < s->data().count(); ++ii) {
                            const auto& it = s->data().item(ii);
                            if (it.filteredOut) continue;
                            if (aType == AxisType::Time && !it.strValues.empty()) {
                                if (auto ed = CalendarCoord::parseDateToEpochDay(it.strValues[0])) {
                                    const double ms = static_cast<double>(*ed) * 86400000.0;
                                    scale->unionExtent(ms, ms);
                                    continue;
                                }
                            }
                            if (!it.values.empty() && std::isfinite(it.values[0]) && it.values.size() >= 5) {
                                scale->unionExtent(it.values[0], it.values[0]);
                            } else {
                                scale->unionExtent(static_cast<double>(ii), static_cast<double>(ii));
                            }
                        }
                    }
                } else if (st == "custom") {
                    for (const auto& it : s->data().items()) {
                        if (it.filteredOut) continue;
                        if (dim == "x" && !it.values.empty()) {
                            scale->unionExtent(it.values[0], it.values[0]);
                        } else if (dim == "y") {
                            for (std::size_t k = 1; k < it.values.size(); ++k) {
                                scale->unionExtent(it.values[k], it.values[k]);
                            }
                        }
                    }
                } else {
                    const bool isHorizBar = (st == "bar" || st == "pictorialBar") && dim == "x" &&
                        ecModel.getComponent("yAxis", s->yAxisIndex()) &&
                        (ecModel.getComponent("yAxis", s->yAxisIndex())->getString("type", "", true) == "category" ||
                         ecModel.getComponent("yAxis", s->yAxisIndex())->has("data", true));
                    const bool stacked = !s->stack().empty() && (dim == "y" || isHorizBar);
                    const auto ext = s->data().getDataExtent(isHorizBar ? 1 : dimIdx, stacked);
                    if (ext.valid()) scale->unionExtent(ext.min, ext.max);
                }
            }
            if (includeZero && !am->getBool("scale", false, true) && aType != AxisType::Log) {
                scale->unionExtent(0.0, 0.0);
            }
        }

        // Fixed min/max/interval from option
        std::optional<double> fixedMin, fixedMax, fixedInterval;
        if (const auto* mn = am->getRaw("min", true)) {
            if (mn->is_string() && *mn == "dataMin") fixedMin = scale->min();
            else if (auto n = util::tryToNumber(*mn)) fixedMin = *n;
        }
        if (const auto* mx = am->getRaw("max", true)) {
            if (mx->is_string() && *mx == "dataMax") fixedMax = scale->max();
            else if (auto n = util::tryToNumber(*mx)) fixedMax = *n;
        }
        if (const auto* iv = am->getRaw("interval", true)) {
            if (auto n = util::tryToNumber(*iv); n && *n > 0.0) fixedInterval = *n;
        }

        // Apply DataZoom window to xAxis (or yAxis if specified), supporting scalar or array xAxisIndex/yAxisIndex (e.g. [0, 1])
        auto dzMatchesAxis = [](const ComponentModel& dz, const std::string& key, int axisIdx, bool defaultMatch) -> bool {
            const Option* spec = dz.getRaw(key, true);
            if (!spec) return defaultMatch;
            if (spec->is_string() && *spec == "all") return true;
            if (spec->is_number_integer()) return spec->get<int>() == axisIdx;
            if (spec->is_array()) {
                for (const auto& el : *spec) {
                    if (el.is_number_integer() && el.get<int>() == axisIdx) return true;
                }
                return false;
            }
            return defaultMatch;
        };
        const auto& dzComps = ecModel.getComponents("dataZoom");
        const auto& dzWindows = ecModel.zoomWindows();
        for (std::size_t zi = 0; zi < dzComps.size() && zi < dzWindows.size(); ++zi) {
            const bool hasXSpec = dzComps[zi]->has("xAxisIndex", true);
            const bool hasYSpec = dzComps[zi]->has("yAxisIndex", true);
            const bool appliesToX = (dim == "x") && dzMatchesAxis(*dzComps[zi], "xAxisIndex", idx, !hasYSpec);
            const bool appliesToY = (dim == "y") && dzMatchesAxis(*dzComps[zi], "yAxisIndex", idx, false);
            if (!appliesToX && !appliesToY) continue;
            const double st = std::clamp(dzWindows[zi].start, 0.0, 100.0) * 0.01;
            const double en = std::clamp(dzWindows[zi].end, 0.0, 100.0) * 0.01;
            if (en > st && (st > 0.001 || en < 0.999)) {
                scale->calcNiceExtent(am->getInt("splitNumber", 5, true), fixedMin, fixedMax, fixedInterval);
                const double lo = scale->min();
                const double hi = scale->max();
                fixedMin = lo + (hi - lo) * st;
                fixedMax = lo + (hi - lo) * en;
            }
        }

        const int splitNumber = am->getInt("splitNumber", dim == "y" ? 5 : 5, true);
        scale->calcNiceExtent(splitNumber, fixedMin, fixedMax, fixedInterval);
        if (auto breaks = parseAxisBreaks(am.get()); !breaks.empty()) {
            scale->setBreaks(std::move(breaks));
        }
        return axis;
    };

    const auto& xModels = ecModel.getComponents("xAxis");
    for (std::size_t i = 0; i < xModels.size(); ++i) {
        xAxes_.push_back(buildAxis(xModels[i], "x", static_cast<int>(i)));
    }
    const auto& yModels = ecModel.getComponents("yAxis");
    for (std::size_t i = 0; i < yModels.size(); ++i) {
        yAxes_.push_back(buildAxis(yModels[i], "y", static_cast<int>(i)));
    }

    // ECharts alignTicks: align secondary value Y-axes to primary Y-axis tick count on the same grid
    for (std::size_t i = 1; i < yAxes_.size(); ++i) {
        auto& yAx = yAxes_[i];
        if (!yAx || !yAx->model || !yAx->model->getBool("alignTicks", false, true)) continue;
        if (yAx->type() != AxisType::Value) continue;
        // Find primary value Y-axis on same grid
        std::shared_ptr<Axis> primary;
        for (std::size_t j = 0; j < i; ++j) {
            if (yAxes_[j] && yAxes_[j]->gridIndex == yAx->gridIndex && yAxes_[j]->type() == AxisType::Value) {
                primary = yAxes_[j];
                break;
            }
        }
        if (!primary || !primary->scale()) continue;
        const int targetSplits = (std::max)(1, static_cast<int>(primary->scale()->getTicks().size()) - 1);
        const double curMin = yAx->scale()->min();
        const double curMax = yAx->scale()->max();
        const double rawSpan = (std::max)(1e-6, curMax - curMin);
        const double niceStep = util::nice(rawSpan / static_cast<double>(targetSplits), false);
        if (niceStep > 0.0 && std::isfinite(niceStep)) {
            const double newMin = std::floor(curMin / niceStep) * niceStep;
            const double newMax = newMin + niceStep * static_cast<double>(targetSplits);
            yAx->scale()->calcNiceExtent(targetSplits, newMin, newMax, niceStep);
        }
    }
}

void CoordinateSystemManager::createPolar(GlobalModel& ecModel, float w, float h) {
    const auto& polarModels = ecModel.getComponents("polar");
    if (polarModels.empty()) return;

    for (std::size_t i = 0; i < polarModels.size(); ++i) {
        const auto& pm = polarModels[i];
        PolarCoord pc;
        pc.index = static_cast<int>(i);
        pc.model = pm;

        float cx = w * 0.5f, cy = h * 0.52f;
        if (const auto* c = pm->getRaw("center", true); c && c->is_array() && c->size() >= 2) {
            cx = static_cast<float>(util::parsePercent((*c)[0], w, cx));
            cy = static_cast<float>(util::parsePercent((*c)[1], h, cy));
        }
        const float minDim = (std::min)(w, h);
        float r0 = 0.0f, r = minDim * 0.36f;
        if (const auto* rad = pm->getRaw("radius", true)) {
            if (rad->is_array() && rad->size() >= 2) {
                r0 = static_cast<float>(util::parsePercent((*rad)[0], minDim * 0.5f, 0.0));
                r = static_cast<float>(util::parsePercent((*rad)[1], minDim * 0.5f, r));
            } else {
                r = static_cast<float>(util::parsePercent(*rad, minDim * 0.5f, r));
            }
        }
        pc.cx = cx; pc.cy = cy; pc.r0 = r0; pc.r = r;

        auto rModel = ecModel.getComponent("radiusAxis", static_cast<int>(i));
        auto aModel = ecModel.getComponent("angleAxis", static_cast<int>(i));
        const float startDeg = aModel ? aModel->getFloat("startAngle", 90.0f, true) : 90.0f;
        pc.startAngle = -startDeg * kPi / 180.0f;
        pc.clockwise = aModel ? aModel->getBool("clockwise", true, true) : true;

        auto makePolarAxis = [&](const std::shared_ptr<ComponentModel>& m, const std::string& dim,
                                 std::pair<float, float> ext, AxisType defType) {
            AxisType t = m ? parseAxisType(m->getString("type", "", true), defType) : defType;
            if (m && m->has("data", true) && m->getRaw("data", true)->is_array()) t = AxisType::Category;
            std::shared_ptr<Scale> sc;
            if (t == AxisType::Category) {
                auto meta = std::make_shared<OrdinalMeta>();
                if (m && m->has("data", true) && m->getRaw("data", true)->is_array()) {
                    for (const auto& el : *m->getRaw("data", true)) meta->parseAndCollect(jsonToLabel(el));
                }
                sc = std::make_shared<OrdinalScale>(meta);
            } else {
                sc = std::make_shared<IntervalScale>();
                for (const auto& s : ecModel.series()) {
                    if (!s->visible || s->coordinateSystem() != "polar" || s->polarIndex() != static_cast<int>(i)) continue;
                    const bool stacked = !s->stack().empty();
                    // Bar values are always stored in dimension 1. A category
                    // radius puts their numeric extent on the angle axis.
                    const bool angularBars = dim == "angle" && s->subType() == "bar" && pc.radiusAxis &&
                                             pc.radiusAxis->type() == AxisType::Category;
                    const auto de = s->data().getDataExtent(dim == "radius" || angularBars ? 1 : 0, stacked);
                    if (de.valid()) sc->unionExtent(de.min, de.max);
                }
                sc->unionExtent(0.0, 0.0);
            }
            std::optional<double> fixedMin, fixedMax;
            if (m && t == AxisType::Value) {
                if (const auto* v = m->getRaw("min", true)) fixedMin = util::tryToNumber(*v);
                if (const auto* v = m->getRaw("max", true)) fixedMax = util::tryToNumber(*v);
            }
            sc->calcNiceExtent(4, fixedMin, fixedMax);
            auto ax = std::make_shared<Axis>(dim, sc, ext);
            ax->onBand = (t == AxisType::Category);
            ax->model = m;
            return ax;
        };

        pc.radiusAxis = makePolarAxis(rModel, "radius", {r0, r}, AxisType::Value);
        pc.angleAxis = makePolarAxis(aModel, "angle",
            {pc.startAngle, pc.startAngle + (pc.clockwise ? kTwoPi : -kTwoPi)}, AxisType::Category);
        polars_.push_back(std::move(pc));
    }
}

void CoordinateSystemManager::createRadar(GlobalModel& ecModel, float w, float h) {
    const auto& radarModels = ecModel.getComponents("radar");
    if (radarModels.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();

    for (std::size_t i = 0; i < radarModels.size(); ++i) {
        const auto& rm = radarModels[i];
        RadarCoord rc;
        rc.index = static_cast<int>(i);
        rc.model = rm;
        rc.shape = rm->getString("shape", "polygon", true);
        rc.splitNumber = (std::max)(2, rm->getInt("splitNumber", 5, true));
        const float startDeg = rm->getFloat("startAngle", 90.0f, true);
        rc.startAngle = -startDeg * kPi / 180.0f;

        rc.cx = w * 0.5f;
        rc.cy = h * (hasTitle ? 0.56f : 0.52f);
        if (const auto* c = rm->getRaw("center", true); c && c->is_array() && c->size() >= 2) {
            rc.cx = static_cast<float>(util::parsePercent((*c)[0], w, rc.cx));
            rc.cy = static_cast<float>(util::parsePercent((*c)[1], h, rc.cy));
        }
        const float minDim = (std::min)(w, h);
        rc.radius = minDim * 0.34f;
        if (const auto* rad = rm->getRaw("radius", true)) {
            rc.radius = static_cast<float>(util::parsePercent(*rad, minDim * 0.5f, rc.radius));
        }

        if (const auto* inds = rm->getRaw("indicator", true); inds && inds->is_array()) {
            for (const auto& ind : *inds) {
                if (!ind.is_object()) continue;
                RadarIndicator ri;
                ri.name = ind.value("name", ind.value("text", std::string{}));
                ri.min = ind.value("min", 0.0);
                ri.max = ind.value("max", 100.0);
                if (ind.contains("color") && ind["color"].is_string()) {
                    ri.color = util::parseColor(ind["color"].get_ref<const std::string&>());
                }
                if (ri.max <= ri.min) ri.max = ri.min + 100.0;
                rc.indicators.push_back(std::move(ri));
            }
        }
        radars_.push_back(std::move(rc));
    }
}

void CoordinateSystemManager::createGeo(GlobalModel& ecModel, float w, float h) {
    const auto& geoModels = ecModel.getComponents("geo");
    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const zr::BoundingRect defaultRect{16.0f, hasTitle ? 48.0f : 16.0f,
                                       (std::max)(24.0f, w - 32.0f),
                                       (std::max)(24.0f, h - (hasTitle ? 64.0f : 32.0f))};

    const auto& roam = ecModel.roamState();
    auto applyGeoTransform = [&](GeoCoord& gc, const Model& m) {
        const float optZoom = std::clamp(m.getFloat("zoom", 1.0f, true), 0.2f, 20.0f);
        float z = optZoom * roam.zoom;
        float px = roam.panX;
        float py = roam.panY;
        const float cx = gc.rect.cx();
        const float cy = gc.rect.cy();
        std::optional<zr::Vec2> center;
        if (const auto* ctr = m.getRaw("center", true)) {
            if (ctr->is_string()) center = gc.regionToPoint(ctr->get_ref<const std::string&>());
            else if (ctr->is_array() && ctr->size() >= 2 && (*ctr)[0].is_number() && (*ctr)[1].is_number())
                center = gc.dataToPoint((*ctr)[0].get<double>(), (*ctr)[1].get<double>());
        }
        if (center) {
            px += (cx - center->x) * z;
            py += (cy - center->y) * z;
        }
        if (std::abs(z - 1.0f) < 1e-4f && std::abs(px) < 1e-3f && std::abs(py) < 1e-3f) return;
        gc.scale *= z;
        gc.offset.x = cx + (gc.offset.x - cx) * z + px;
        gc.offset.y = cy + (gc.offset.y - cy) * z + py;
        for (auto& reg : gc.regions) {
            for (auto& poly : reg.polygons) {
                for (auto& pt : poly) {
                    pt.x = cx + (pt.x - cx) * z + px;
                    pt.y = cy + (pt.y - cy) * z + py;
                }
            }
            reg.centroid.x = cx + (reg.centroid.x - cx) * z + px;
            reg.centroid.y = cy + (reg.centroid.y - cy) * z + py;
        }
    };

    for (std::size_t i = 0; i < geoModels.size(); ++i) {
        const auto& gm = geoModels[i];
        GeoCoord gc;
        gc.index = static_cast<int>(i);
        gc.model = gm;
        gc.mapName = gm->getString("map", "", true);
        gc.aspectScale = std::clamp(gm->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f);
        gc.useMercator = (gm->getString("projection", "", true) == "mercator");
        if (const auto* inlineGeo = gm->getRaw("geoJson", true)) {
            gc.buildFromMapData(util::parseGeoJson(*inlineGeo, gc.mapName), defaultRect);
        } else if (const auto* reg = util::getRegisteredMap(gc.mapName)) {
            gc.buildFromMapData(*reg, defaultRect);
        }
        applyGeoTransform(gc, *gm);
        geos_.push_back(std::move(gc));
    }

    // Also create GeoCoord for standalone `type: "map"` series without an explicit `geo` component
    for (const auto& s : ecModel.series()) {
        if (s->subType() != "map") continue;
        if (s->geoIndex() >= 0 && static_cast<std::size_t>(s->geoIndex()) < geos_.size()) continue;
        GeoCoord gc;
        gc.index = static_cast<int>(geos_.size());
        gc.mapName = s->getString("map", "", true);
        gc.aspectScale = std::clamp(s->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f);
        gc.useMercator = (s->getString("projection", "", true) == "mercator");
        // Check inline per-datum `geometry` polygons first if present, else geoJson or registered/built-in map
        util::GeoMapData inlineCombined;
        inlineCombined.name = gc.mapName;
        for (const auto& it : s->data().items()) {
            if (it.rawItem.is_object() && it.rawItem.contains("geometry")) {
                auto parsed = util::parseGeoJson(it.rawItem["geometry"], it.name);
                for (auto& region : parsed.regions) {
                    if (region.name.empty()) region.name = it.name;
                    inlineCombined.regions.push_back(std::move(region));
                }
            }
        }
        if (const auto* inlineGeo = s->getRaw("geoJson", true)) {
            gc.buildFromMapData(util::parseGeoJson(*inlineGeo, gc.mapName), defaultRect);
        } else if (!inlineCombined.regions.empty()) {
            gc.buildFromMapData(inlineCombined, defaultRect);
        } else if (const auto* reg = util::getRegisteredMap(gc.mapName)) {
            gc.buildFromMapData(*reg, defaultRect);
        }
        applyGeoTransform(gc, *s);
        geos_.push_back(std::move(gc));
    }
}

std::optional<Cartesian2D> CoordinateSystemManager::getCartesian(int xAxisIndex, int yAxisIndex) const {
    if (xAxisIndex < 0 || static_cast<std::size_t>(xAxisIndex) >= xAxes_.size()) return std::nullopt;
    if (yAxisIndex < 0 || static_cast<std::size_t>(yAxisIndex) >= yAxes_.size()) return std::nullopt;
    Cartesian2D c;
    c.xAxisIndex = xAxisIndex;
    c.yAxisIndex = yAxisIndex;
    c.xAxis = xAxes_[static_cast<std::size_t>(xAxisIndex)];
    c.yAxis = yAxes_[static_cast<std::size_t>(yAxisIndex)];
    c.gridIndex = c.xAxis->gridIndex;
    if (c.gridIndex >= 0 && static_cast<std::size_t>(c.gridIndex) < grids_.size()) {
        c.rect = grids_[static_cast<std::size_t>(c.gridIndex)].rect;
    }
    return c;
}

const PolarCoord* CoordinateSystemManager::getPolar(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= polars_.size()) return nullptr;
    return &polars_[static_cast<std::size_t>(idx)];
}

const RadarCoord* CoordinateSystemManager::getRadar(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= radars_.size()) return nullptr;
    return &radars_[static_cast<std::size_t>(idx)];
}

const GeoCoord* CoordinateSystemManager::getGeo(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= geos_.size()) return nullptr;
    return &geos_[static_cast<std::size_t>(idx)];
}

const SingleAxisCoord* CoordinateSystemManager::getSingleAxis(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= singleAxes_.size()) return nullptr;
    return &singleAxes_[static_cast<std::size_t>(idx)];
}

const ParallelCoord* CoordinateSystemManager::getParallel(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= parallels_.size()) return nullptr;
    return &parallels_[static_cast<std::size_t>(idx)];
}

const CalendarCoord* CoordinateSystemManager::getCalendar(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= calendars_.size()) return nullptr;
    return &calendars_[static_cast<std::size_t>(idx)];
}

const MatrixCoord* CoordinateSystemManager::getMatrix(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= matrices_.size()) return nullptr;
    return &matrices_[static_cast<std::size_t>(idx)];
}

zr::Vec2 SingleAxisCoord::dataToPoint(double val) const {
    const float c = axis ? axis->dataToCoord(val) : rect.x;
    if (orient == "vertical") {
        return {rect.cx(), c};
    }
    return {c, rect.cy()};
}

zr::Vec2 ParallelCoord::dataToPoint(std::size_t axisIdx, double val) const {
    if (axisIdx >= axes.size() || !axes[axisIdx].axis) return {rect.x, rect.y};
    const auto& pa = axes[axisIdx];
    const float c = pa.axis->dataToCoord(val);
    if (layout == "vertical") {
        return {c, pa.pos};
    }
    return {pa.pos, c};
}

std::optional<int> CalendarCoord::parseDateToEpochDay(const std::string& dateStr) {
    if (dateStr.empty()) return std::nullopt;
    int y = 0, m = 1, d = 1;
    int parts = 0;
    const char* p = dateStr.c_str();
    char* end = nullptr;
    y = static_cast<int>(std::strtol(p, &end, 10));
    if (end == p) return std::nullopt;
    parts = 1;
    if (*end == '-' || *end == '/') {
        p = end + 1;
        m = static_cast<int>(std::strtol(p, &end, 10));
        if (end != p) parts = 2;
        if (*end == '-' || *end == '/') {
            p = end + 1;
            d = static_cast<int>(std::strtol(p, &end, 10));
            if (end != p) parts = 3;
        }
    }
    if (parts == 1) { m = 1; d = 1; }
    else if (parts == 2) { d = 1; }
    m = std::clamp(m, 1, 12);
    d = std::clamp(d, 1, daysInMonth(y, m));
    return civilToEpochDay(y, m, d);
}

void CalendarCoord::epochDayToYmd(int epochDay, int& y, int& m, int& d, int& weekday) {
    epochDayToCivil(epochDay, y, m, d);
    // 1970-01-01 was Thursday (4)
    weekday = ((epochDay + 4) % 7 + 7) % 7;
}

std::optional<zr::BoundingRect> CalendarCoord::dateToCell(int epochDay) const {
    if (epochDay < startEpochDay || epochDay > endEpochDay) return std::nullopt;
    const int offset = (epochDay - startEpochDay) + startWeekday;
    const int weekIdx = offset / 7;
    const int dow = offset % 7;
    if (orient == "vertical") {
        return zr::BoundingRect{
            rect.x + static_cast<float>(dow) * cellWidth,
            rect.y + static_cast<float>(weekIdx) * cellHeight,
            cellWidth,
            cellHeight
        };
    }
    return zr::BoundingRect{
        rect.x + static_cast<float>(weekIdx) * cellWidth,
        rect.y + static_cast<float>(dow) * cellHeight,
        cellWidth,
        cellHeight
    };
}

std::optional<zr::BoundingRect> CalendarCoord::dateToCell(const std::string& dateStr) const {
    auto day = parseDateToEpochDay(dateStr);
    if (!day) return std::nullopt;
    return dateToCell(*day);
}

std::optional<zr::Vec2> CalendarCoord::dataToPoint(const std::string& dateStr) const {
    auto cell = dateToCell(dateStr);
    if (!cell) return std::nullopt;
    return zr::Vec2{cell->cx(), cell->cy()};
}

int MatrixCoord::resolveCol(const Option& xKey) const {
    if (xKey.is_number_integer()) {
        const int idx = xKey.get<int>();
        if (idx >= 0 && idx < colCount) return idx;
    } else if (xKey.is_number()) {
        const int idx = static_cast<int>(std::llround(xKey.get<double>()));
        if (idx >= 0 && idx < colCount) return idx;
    } else if (xKey.is_string()) {
        const auto& s = xKey.get_ref<const std::string&>();
        for (int i = 0; i < static_cast<int>(xLeafNames.size()); ++i) {
            if (xLeafNames[static_cast<std::size_t>(i)] == s) return i;
        }
    }
    return -1;
}

int MatrixCoord::resolveRow(const Option& yKey) const {
    if (yKey.is_number_integer()) {
        const int idx = yKey.get<int>();
        if (idx >= 0 && idx < rowCount) return idx;
    } else if (yKey.is_number()) {
        const int idx = static_cast<int>(std::llround(yKey.get<double>()));
        if (idx >= 0 && idx < rowCount) return idx;
    } else if (yKey.is_string()) {
        const auto& s = yKey.get_ref<const std::string&>();
        for (int i = 0; i < static_cast<int>(yLeafNames.size()); ++i) {
            if (yLeafNames[static_cast<std::size_t>(i)] == s) return i;
        }
    }
    return -1;
}

std::optional<zr::BoundingRect> MatrixCoord::getCellRect(const Option& xKey, const Option& yKey) const {
    const int c = resolveCol(xKey);
    const int r = resolveRow(yKey);
    if (c < 0 || r < 0 || c + 1 >= static_cast<int>(colX.size()) || r + 1 >= static_cast<int>(rowY.size())) {
        return std::nullopt;
    }
    return zr::BoundingRect{
        colX[static_cast<std::size_t>(c)],
        rowY[static_cast<std::size_t>(r)],
        colX[static_cast<std::size_t>(c + 1)] - colX[static_cast<std::size_t>(c)],
        rowY[static_cast<std::size_t>(r + 1)] - rowY[static_cast<std::size_t>(r)]
    };
}

std::optional<zr::Vec2> MatrixCoord::dataToPoint(const Option& xKey, const Option& yKey) const {
    auto r = getCellRect(xKey, yKey);
    if (!r) return std::nullopt;
    return zr::Vec2{r->cx(), r->cy()};
}

void CoordinateSystemManager::createSingleAxis(GlobalModel& ecModel, float w, float h) {
    const auto& models = ecModel.getComponents("singleAxis");
    if (models.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const bool hasLegend = !ecModel.getComponents("legend").empty() &&
        ecModel.getComponent("legend", 0)->getBool("show", true, true);
    const float defaultTop = (hasTitle ? 48.0f : 24.0f) + (hasLegend ? 26.0f : 0.0f);

    for (std::size_t i = 0; i < models.size(); ++i) {
        const auto& m = models[i];
        SingleAxisCoord sc;
        sc.index = static_cast<int>(i);
        sc.model = m;
        sc.orient = m->getString("orient", "horizontal", true);

        util::BoxLayoutParams lp;
        lp.left = m->has("left", true) ? *m->getRaw("left", true) : Option(48.0);
        lp.right = m->has("right", true) ? *m->getRaw("right", true) : Option(48.0);
        lp.top = m->has("top", true) ? *m->getRaw("top", true) : Option(defaultTop);
        lp.bottom = m->has("bottom", true) ? *m->getRaw("bottom", true) : Option(44.0);
        if (m->has("width", true)) lp.width = *m->getRaw("width", true);
        if (m->has("height", true)) lp.height = *m->getRaw("height", true);
        sc.rect = util::getLayoutRect(lp, w, h);

        const bool hasExplicitData = m->has("data", true) && m->getRaw("data", true)->is_array();
        const AxisType aType = parseAxisType(m->getString("type", "", true),
                                             hasExplicitData ? AxisType::Category : AxisType::Value);
        std::shared_ptr<Scale> scale;
        if (aType == AxisType::Category) {
            auto meta = std::make_shared<OrdinalMeta>();
            if (hasExplicitData) {
                for (const auto& el : *m->getRaw("data", true)) meta->parseAndCollect(jsonToLabel(el));
            }
            scale = std::make_shared<OrdinalScale>(meta);
        } else if (aType == AxisType::Log) {
            scale = std::make_shared<LogScale>(m->getNumber("logBase", 10.0, true));
        } else if (aType == AxisType::Time) {
            scale = std::make_shared<TimeScale>();
        } else {
            scale = std::make_shared<IntervalScale>();
        }

        if (aType != AxisType::Category) {
            for (const auto& s : ecModel.series()) {
                if (!s->visible || s->coordinateSystem() != "singleAxis" ||
                    s->singleAxisIndex() != static_cast<int>(i)) continue;
                if (s->subType() == "themeRiver") {
                    if (const auto* rawData = s->getRaw("data", true); rawData && rawData->is_array()) {
                        for (const auto& row : *rawData) {
                            if (row.is_array() && !row.empty()) {
                                if (auto num = util::tryToNumber(row[0])) {
                                    scale->unionExtent(*num, *num);
                                } else if (row[0].is_string()) {
                                    if (auto ed = CalendarCoord::parseDateToEpochDay(row[0].get<std::string>())) {
                                        scale->unionExtent(static_cast<double>(*ed) * 86400000.0,
                                                           static_cast<double>(*ed) * 86400000.0);
                                    }
                                }
                            }
                        }
                    }
                } else {
                    const auto ext = s->data().getDataExtent(0, false);
                    if (ext.valid()) scale->unionExtent(ext.min, ext.max);
                }
            }
        }

        std::optional<double> fixedMin, fixedMax;
        if (const auto* mn = m->getRaw("min", true)) fixedMin = util::tryToNumber(*mn);
        if (const auto* mx = m->getRaw("max", true)) fixedMax = util::tryToNumber(*mx);
        scale->calcNiceExtent(m->getInt("splitNumber", 5, true), fixedMin, fixedMax);
        if (auto breaks = parseAxisBreaks(m.get()); !breaks.empty()) scale->setBreaks(std::move(breaks));

        const std::pair<float, float> ext = sc.orient == "vertical"
            ? std::make_pair(sc.rect.bottom(), sc.rect.y)
            : std::make_pair(sc.rect.x, sc.rect.right());
        sc.axis = std::make_shared<Axis>("single", scale, ext);
        sc.axis->onBand = (aType == AxisType::Category) && m->getBool("boundaryGap", true, true);
        sc.axis->inverse = m->getBool("inverse", false, true);
        sc.axis->model = m;

        singleAxes_.push_back(std::move(sc));
    }
}

void CoordinateSystemManager::createParallel(GlobalModel& ecModel, float w, float h) {
    const auto& pModels = ecModel.getComponents("parallel");
    const auto& paModels = ecModel.getComponents("parallelAxis");
    if (pModels.empty() && paModels.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const bool hasLegend = !ecModel.getComponents("legend").empty() &&
        ecModel.getComponent("legend", 0)->getBool("show", true, true);
    const float defaultTop = (hasTitle ? 56.0f : 36.0f) + (hasLegend ? 26.0f : 0.0f);

    for (std::size_t pi = 0; pi < pModels.size(); ++pi) {
        const auto& pm = pModels[pi];
        ParallelCoord pc;
        pc.index = static_cast<int>(pi);
        pc.model = pm;
        pc.layout = pm->getString("layout", "horizontal", true);

        util::BoxLayoutParams lp;
        lp.left = pm->has("left", true) ? *pm->getRaw("left", true) : Option(56.0);
        lp.right = pm->has("right", true) ? *pm->getRaw("right", true) : Option(56.0);
        lp.top = pm->has("top", true) ? *pm->getRaw("top", true) : Option(defaultTop);
        lp.bottom = pm->has("bottom", true) ? *pm->getRaw("bottom", true) : Option(40.0);
        if (pm->has("width", true)) lp.width = *pm->getRaw("width", true);
        if (pm->has("height", true)) lp.height = *pm->getRaw("height", true);
        pc.rect = util::getLayoutRect(lp, w, h);

        std::vector<std::shared_ptr<ComponentModel>> myAxes;
        for (const auto& am : paModels) {
            if (am->getInt("parallelIndex", 0, true) == static_cast<int>(pi)) {
                myAxes.push_back(am);
            }
        }
        std::sort(myAxes.begin(), myAxes.end(), [](const auto& a, const auto& b) {
            return a->getInt("dim", 0, true) < b->getInt("dim", 0, true);
        });

        const std::size_t axisCount = myAxes.size();
        for (std::size_t ai = 0; ai < axisCount; ++ai) {
            const auto& am = myAxes[ai];
            ParallelAxisItem item;
            item.dim = am->getInt("dim", static_cast<int>(ai), true);
            item.name = am->getString("name", "Dim " + std::to_string(item.dim), true);
            item.model = am;

            const float t = axisCount > 1
                ? static_cast<float>(ai) / static_cast<float>(axisCount - 1)
                : 0.5f;
            item.pos = pc.layout == "vertical"
                ? (pc.rect.y + t * pc.rect.height)
                : (pc.rect.x + t * pc.rect.width);

            const bool hasExplicitData = am->has("data", true) && am->getRaw("data", true)->is_array();
            const AxisType aType = parseAxisType(am->getString("type", "", true),
                                                 hasExplicitData ? AxisType::Category : AxisType::Value);
            std::shared_ptr<Scale> scale;
            if (aType == AxisType::Category) {
                auto meta = std::make_shared<OrdinalMeta>();
                if (hasExplicitData) {
                    for (const auto& el : *am->getRaw("data", true)) meta->parseAndCollect(jsonToLabel(el));
                }
                scale = std::make_shared<OrdinalScale>(meta);
            } else if (aType == AxisType::Log) {
                scale = std::make_shared<LogScale>(am->getNumber("logBase", 10.0, true));
            } else {
                scale = std::make_shared<IntervalScale>();
                for (const auto& s : ecModel.series()) {
                    if (!s->visible || s->coordinateSystem() != "parallel" ||
                        s->parallelIndex() != static_cast<int>(pi)) continue;
                    if (const auto* rawData = s->getRaw("data", true); rawData && rawData->is_array()) {
                        for (const auto& row : *rawData) {
                            const Option* arr = row.is_array() ? &row
                                : (row.is_object() && row.contains("value") && row["value"].is_array() ? &row["value"] : nullptr);
                            if (arr && item.dim >= 0 && static_cast<std::size_t>(item.dim) < arr->size()) {
                                if (auto v = util::tryToNumber((*arr)[static_cast<std::size_t>(item.dim)])) {
                                    scale->unionExtent(*v, *v);
                                }
                            }
                        }
                    }
                }
            }

            std::optional<double> fMin, fMax;
            if (const auto* mn = am->getRaw("min", true)) fMin = util::tryToNumber(*mn);
            if (const auto* mx = am->getRaw("max", true)) fMax = util::tryToNumber(*mx);
            scale->calcNiceExtent(am->getInt("splitNumber", 4, true), fMin, fMax);

            const std::pair<float, float> ext = pc.layout == "vertical"
                ? std::make_pair(pc.rect.x, pc.rect.right())
                : std::make_pair(pc.rect.bottom(), pc.rect.y);
            item.axis = std::make_shared<Axis>("dim" + std::to_string(item.dim), scale, ext);
            item.axis->inverse = am->getBool("inverse", false, true);
            item.axis->onBand = (aType == AxisType::Category);
            item.axis->model = am;
            pc.axes.push_back(std::move(item));
        }

        parallels_.push_back(std::move(pc));
    }
}

void CoordinateSystemManager::createCalendar(GlobalModel& ecModel, float w, float h) {
    const auto& calModels = ecModel.getComponents("calendar");
    if (calModels.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const float defaultTop = hasTitle ? 64.0f : 44.0f;

    for (std::size_t i = 0; i < calModels.size(); ++i) {
        const auto& cm = calModels[i];
        CalendarCoord cc;
        cc.index = static_cast<int>(i);
        cc.model = cm;
        cc.orient = cm->getString("orient", "horizontal", true);

        // Parse range: 2025 | "2025" | "2025-06" | ["2025-01-01", "2025-06-30"]
        int startDay = civilToEpochDay(2025, 1, 1);
        int endDay = civilToEpochDay(2025, 12, 31);
        if (const auto* range = cm->getRaw("range", true)) {
            if (range->is_number_integer()) {
                const int yr = range->get<int>();
                startDay = civilToEpochDay(yr, 1, 1);
                endDay = civilToEpochDay(yr, 12, 31);
            } else if (range->is_string()) {
                const std::string rs = range->get<std::string>();
                if (rs.size() <= 4) {
                    const int yr = std::atoi(rs.c_str());
                    startDay = civilToEpochDay(yr, 1, 1);
                    endDay = civilToEpochDay(yr, 12, 31);
                } else if (rs.size() <= 7) {
                    // YYYY-MM
                    int yr = 2025, mo = 1;
                    if (std::sscanf(rs.c_str(), "%d-%d", &yr, &mo) == 2) {
                        mo = std::clamp(mo, 1, 12);
                        startDay = civilToEpochDay(yr, mo, 1);
                        endDay = civilToEpochDay(yr, mo, daysInMonth(yr, mo));
                    }
                } else if (auto d = CalendarCoord::parseDateToEpochDay(rs)) {
                    startDay = *d;
                    endDay = *d + 30;
                }
            } else if (range->is_array() && range->size() >= 2) {
                auto resolveEnd = [](const Option& v, bool isEnd) -> std::optional<int> {
                    if (v.is_number_integer()) {
                        const int yr = v.get<int>();
                        return civilToEpochDay(yr, isEnd ? 12 : 1, isEnd ? 31 : 1);
                    }
                    if (v.is_string()) {
                        const std::string s = v.get<std::string>();
                        if (s.size() <= 7 && s.find('-') != std::string::npos) {
                            int yr = 2025, mo = 1;
                            if (std::sscanf(s.c_str(), "%d-%d", &yr, &mo) == 2) {
                                mo = std::clamp(mo, 1, 12);
                                return civilToEpochDay(yr, mo, isEnd ? daysInMonth(yr, mo) : 1);
                            }
                        }
                        return CalendarCoord::parseDateToEpochDay(s);
                    }
                    return std::nullopt;
                };
                if (auto sd = resolveEnd((*range)[0], false)) startDay = *sd;
                if (auto ed = resolveEnd((*range)[1], true)) endDay = *ed;
            }
        }
        if (endDay < startDay) std::swap(startDay, endDay);
        cc.startEpochDay = startDay;
        cc.endEpochDay = endDay;

        int sy = 2025, sm = 1, sd = 1, swd = 0;
        CalendarCoord::epochDayToYmd(startDay, sy, sm, sd, swd);
        int ey = 2025, em = 12, ed = 31, ewd = 0;
        CalendarCoord::epochDayToYmd(endDay, ey, em, ed, ewd);
        cc.startYear = sy;
        cc.endYear = ey;
        cc.startWeekday = swd;
        const int totalSlots = (endDay - startDay) + swd + 1;
        cc.weekCount = (std::max)(1, (totalSlots + 6) / 7);

        util::BoxLayoutParams lp;
        lp.left = cm->has("left", true) ? *cm->getRaw("left", true) : Option(52.0);
        lp.right = cm->has("right", true) ? *cm->getRaw("right", true) : Option(24.0);
        lp.top = cm->has("top", true) ? *cm->getRaw("top", true) : Option(defaultTop);
        lp.bottom = cm->has("bottom", true) ? *cm->getRaw("bottom", true) : Option(44.0);
        if (cm->has("width", true)) lp.width = *cm->getRaw("width", true);
        if (cm->has("height", true)) lp.height = *cm->getRaw("height", true);
        const zr::BoundingRect box = util::getLayoutRect(lp, w, h);

        const int cols = (cc.orient == "vertical") ? 7 : cc.weekCount;
        const int rows = (cc.orient == "vertical") ? cc.weekCount : 7;
        float cw = box.width / static_cast<float>(cols);
        float ch = box.height / static_cast<float>(rows);

        if (const auto* cs = cm->getRaw("cellSize", true)) {
            if (cs->is_number()) {
                cw = ch = (std::max)(4.0f, cs->get<float>());
            } else if (cs->is_array() && cs->size() >= 2) {
                if ((*cs)[0].is_number()) cw = (std::max)(4.0f, (*cs)[0].get<float>());
                if ((*cs)[1].is_number()) ch = (std::max)(4.0f, (*cs)[1].get<float>());
            }
        }
        // Fit inside box if cellSize overflows
        if (cw * static_cast<float>(cols) > box.width && !cm->has("width", true)) {
            cw = box.width / static_cast<float>(cols);
        }
        if (ch * static_cast<float>(rows) > box.height && !cm->has("height", true)) {
            ch = box.height / static_cast<float>(rows);
        }
        cc.cellWidth = (std::max)(3.0f, cw);
        cc.cellHeight = (std::max)(3.0f, ch);
        cc.rect = {box.x, box.y, cc.cellWidth * static_cast<float>(cols), cc.cellHeight * static_cast<float>(rows)};

        calendars_.push_back(std::move(cc));
    }
}

void CoordinateSystemManager::createMatrix(GlobalModel& ecModel, float w, float h) {
    const auto& matModels = ecModel.getComponents("matrix");
    if (matModels.empty()) return;

    const bool hasTitle = !ecModel.getComponents("title").empty() &&
        !ecModel.getComponent("title", 0)->getString("text", "", true).empty();
    const float defaultTop = hasTitle ? 52.0f : 24.0f;

    for (std::size_t i = 0; i < matModels.size(); ++i) {
        const auto& mm = matModels[i];
        MatrixCoord mc;
        mc.index = static_cast<int>(i);
        mc.model = mm;

        util::BoxLayoutParams lp;
        lp.left = mm->has("left", true) ? *mm->getRaw("left", true) : Option(36.0);
        lp.right = mm->has("right", true) ? *mm->getRaw("right", true) : Option(36.0);
        lp.top = mm->has("top", true) ? *mm->getRaw("top", true) : Option(defaultTop);
        lp.bottom = mm->has("bottom", true) ? *mm->getRaw("bottom", true) : Option(32.0);
        if (mm->has("width", true)) lp.width = *mm->getRaw("width", true);
        if (mm->has("height", true)) lp.height = *mm->getRaw("height", true);
        mc.rect = util::getLayoutRect(lp, w, h);

        auto parseDim = [&](const char* key, std::vector<MatrixHeaderCell>& headers,
                            std::vector<std::string>& leafNames, int& levels, int& leafCount) {
            std::vector<MatrixNodeTemp> roots;
            if (const auto* dimOpt = mm->getRaw(key, true)) {
                const Option* dataArr = nullptr;
                if (dimOpt->is_object() && dimOpt->contains("data") && (*dimOpt)["data"].is_array()) {
                    dataArr = &(*dimOpt)["data"];
                } else if (dimOpt->is_array()) {
                    dataArr = dimOpt;
                }
                if (dataArr) {
                    for (const auto& item : *dataArr) {
                        roots.push_back(parseMatrixNode(item, 0));
                    }
                }
            }
            if (roots.empty()) {
                levels = 0;
                leafCount = 1;
                leafNames.push_back("0");
                return;
            }
            int nextLeaf = 0;
            int maxDepth = 0;
            for (auto& r : roots) layoutMatrixTree(r, nextLeaf, maxDepth, leafNames);
            levels = maxDepth + 1;
            leafCount = (std::max)(1, nextLeaf);
            for (const auto& r : roots) flattenMatrixHeaders(r, headers);
        };

        parseDim("x", mc.xHeaders, mc.xLeafNames, mc.xLevels, mc.colCount);
        parseDim("y", mc.yHeaders, mc.yLeafNames, mc.yLevels, mc.rowCount);

        const float yHeaderColW = mc.yLevels > 0
            ? (std::min)(96.0f, mc.rect.width * 0.28f / static_cast<float>(mc.yLevels))
            : 0.0f;
        const float xHeaderRowH = mc.xLevels > 0
            ? (std::min)(34.0f, mc.rect.height * 0.25f / static_cast<float>(mc.xLevels))
            : 0.0f;

        const float cornerW = yHeaderColW * static_cast<float>(mc.yLevels);
        const float cornerH = xHeaderRowH * static_cast<float>(mc.xLevels);

        mc.cornerRect = {mc.rect.x, mc.rect.y, cornerW, cornerH};
        mc.bodyRect = {
            mc.rect.x + cornerW,
            mc.rect.y + cornerH,
            (std::max)(16.0f, mc.rect.width - cornerW),
            (std::max)(16.0f, mc.rect.height - cornerH)
        };

        mc.colX.resize(static_cast<std::size_t>(mc.colCount) + 1);
        for (int c = 0; c <= mc.colCount; ++c) {
            mc.colX[static_cast<std::size_t>(c)] =
                mc.bodyRect.x + mc.bodyRect.width * static_cast<float>(c) / static_cast<float>(mc.colCount);
        }
        mc.rowY.resize(static_cast<std::size_t>(mc.rowCount) + 1);
        for (int r = 0; r <= mc.rowCount; ++r) {
            mc.rowY[static_cast<std::size_t>(r)] =
                mc.bodyRect.y + mc.bodyRect.height * static_cast<float>(r) / static_cast<float>(mc.rowCount);
        }

        // Assign bounding rects for x header cells
        for (auto& hc : mc.xHeaders) {
            const float x0 = mc.colX[static_cast<std::size_t>(std::clamp(hc.leafStart, 0, mc.colCount))];
            const float x1 = mc.colX[static_cast<std::size_t>(std::clamp(hc.leafStart + hc.leafSpan, 0, mc.colCount))];
            const float y0 = mc.rect.y + static_cast<float>(hc.level) * xHeaderRowH;
            // Leaf headers stretch down to body top
            const bool isLeaf = (hc.leafSpan == 1 &&
                std::none_of(mc.xHeaders.begin(), mc.xHeaders.end(), [&](const MatrixHeaderCell& o) {
                    return o.level > hc.level && o.leafStart == hc.leafStart;
                }));
            const float hSpan = isLeaf ? (mc.bodyRect.y - y0) : xHeaderRowH;
            hc.rect = {x0, y0, x1 - x0, hSpan};
        }
        // Assign bounding rects for y header cells
        for (auto& hc : mc.yHeaders) {
            const float y0 = mc.rowY[static_cast<std::size_t>(std::clamp(hc.leafStart, 0, mc.rowCount))];
            const float y1 = mc.rowY[static_cast<std::size_t>(std::clamp(hc.leafStart + hc.leafSpan, 0, mc.rowCount))];
            const float x0 = mc.rect.x + static_cast<float>(hc.level) * yHeaderColW;
            const bool isLeaf = (hc.leafSpan == 1 &&
                std::none_of(mc.yHeaders.begin(), mc.yHeaders.end(), [&](const MatrixHeaderCell& o) {
                    return o.level > hc.level && o.leafStart == hc.leafStart;
                }));
            const float wSpan = isLeaf ? (mc.bodyRect.x - x0) : yHeaderColW;
            hc.rect = {x0, y0, wSpan, y1 - y0};
        }

        matrices_.push_back(std::move(mc));
    }
}

} // namespace gChart
