#include "gChart/chart/charts.h"
#include "gChart/data/graph.h"
#include "gChart/data/tree.h"
#include "gChart/layout/layouts.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/layout.h"
#include "gChart/util/number.h"
#include "gChart/util/symbol.h"
#include "gChart/zrender/shapes.h"

#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <unordered_map>

namespace gChart::chart {

namespace {

constexpr float kPi = 3.14159265358979323846f;

zr::BoundingRect extendedSeriesRect(const SeriesModel& seriesModel, const RenderContext& ctx) {
    const bool hasTitle = ctx.showTitle && !ctx.ecModel.getComponents("title").empty();
    const bool hasLegend = ctx.showLegend && !ctx.legendItems.empty();
    const float defaultTop = (hasTitle ? 48.0f : 24.0f) + (hasLegend ? 26.0f : 0.0f);
    util::BoxLayoutParams lp;
    lp.left = seriesModel.has("left", true) ? *seriesModel.getRaw("left", true) : Option(48.0);
    lp.right = seriesModel.has("right", true) ? *seriesModel.getRaw("right", true) : Option(64.0);
    lp.top = seriesModel.has("top", true) ? *seriesModel.getRaw("top", true) : Option(defaultTop);
    lp.bottom = seriesModel.has("bottom", true) ? *seriesModel.getRaw("bottom", true) : Option(32.0);
    if (seriesModel.has("width", true)) lp.width = *seriesModel.getRaw("width", true);
    if (seriesModel.has("height", true)) lp.height = *seriesModel.getRaw("height", true);
    return util::getLayoutRect(lp, ctx.width, ctx.height);
}

void applyTreeCollapseState(TreeNode& node, int seriesIdx, const GlobalModel& ecModel,
                            std::optional<int> initialDepth) {
    if (node.name != "__root__") {
        if (initialDepth && !node.children.empty() && (node.depth - 1) >= *initialDepth &&
            !(node.rawItem.is_object() && node.rawItem.contains("collapsed"))) {
            node.collapsed = true;
        }
        if (auto ov = ecModel.treeNodeCollapsed(seriesIdx, node.id)) {
            node.collapsed = *ov;
        }
    }
    for (auto& ch : node.children) {
        applyTreeCollapseState(*ch, seriesIdx, ecModel, initialDepth);
    }
}

void emitTreeRecursive(const TreeNode& node,
                       const SeriesModel& seriesModel,
                       RenderContext& ctx,
                       zr::Group& group,
                       const std::string& layoutMode,
                       const std::string& orient,
                       const std::string& edgeShape,
                       const std::string& symbol,
                       float symbolSize,
                       const zr::Color& lineColor,
                       float lineWidth,
                       bool showLabel,
                       float labelFontSize,
                       bool expandAndCollapse) {
    const zr::Color nodeCol = node.color.value_or(
        ctx.ecModel.getPaletteColor(static_cast<std::size_t>(node.depth)));

    // Draw edges to children first
    if (!node.collapsed) {
        for (const auto& ch : node.children) {
            if (edgeShape == "polyline" && layoutMode != "radial") {
                auto* poly = group.addNew<zr::Polyline>();
                if (orient == "TB" || orient == "BT") {
                    const float midY = (node.y + ch->y) * 0.5f;
                    poly->points = {{node.x, node.y}, {node.x, midY}, {ch->x, midY}, {ch->x, ch->y}};
                } else {
                    const float midX = (node.x + ch->x) * 0.5f;
                    poly->points = {{node.x, node.y}, {midX, node.y}, {midX, ch->y}, {ch->x, ch->y}};
                }
                poly->silent = true;
                poly->z = seriesModel.z();
                poly->style.stroke = zr::Paint::solid(lineColor);
                poly->style.lineWidth = lineWidth;
            } else {
                auto* curve = group.addNew<zr::BezierCurve>();
                curve->x1 = node.x;
                curve->y1 = node.y;
                curve->x2 = ch->x;
                curve->y2 = ch->y;
                if (layoutMode == "radial") {
                    const float mx = (node.x + ch->x) * 0.5f;
                    const float my = (node.y + ch->y) * 0.5f;
                    curve->cpx1 = mx; curve->cpy1 = my;
                    curve->cpx2 = mx; curve->cpy2 = my;
                } else if (orient == "TB" || orient == "BT") {
                    const float midY = (node.y + ch->y) * 0.5f;
                    curve->cpx1 = node.x; curve->cpy1 = midY;
                    curve->cpx2 = ch->x; curve->cpy2 = midY;
                } else {
                    const float midX = (node.x + ch->x) * 0.5f;
                    curve->cpx1 = midX; curve->cpy1 = node.y;
                    curve->cpx2 = midX; curve->cpy2 = ch->y;
                }
                curve->silent = true;
                curve->z = seriesModel.z();
                curve->style.stroke = zr::Paint::solid(lineColor);
                curve->style.lineWidth = lineWidth;
            }
        }
    }

    // Draw node symbol
    zr::Style st;
    if (node.collapsed && !node.children.empty()) {
        st.fill = zr::Paint::solid(nodeCol);
        st.stroke = zr::Paint::solid(util::liftColor(nodeCol, -0.25f));
        st.lineWidth = 1.5f;
    } else {
        st.fill = zr::Paint::solid(zr::Color::White);
        st.stroke = zr::Paint::solid(nodeCol);
        st.lineWidth = 1.8f;
    }
    if (auto sym = util::createSymbol(symbol, node.x, node.y, symbolSize, symbolSize, nodeCol, &st)) {
        sym->z = seriesModel.z() + 2;
        sym->ecData.hasDatum = true;
        sym->ecData.seriesIndex = seriesModel.seriesIndex();
        sym->ecData.dataIndex = node.dataIndex;
        sym->ecData.dataId = node.id;
        sym->ecData.dataName = node.name;
        sym->ecData.seriesName = seriesModel.name();
        sym->ecData.value = node.value;
        sym->ecData.isTreeCollapsible = expandAndCollapse && !node.children.empty();
        sym->ecData.treeNodeCollapsed = node.collapsed;
        applyDatumInteractionState(*sym, ctx, node.id, seriesModel.name(), nodeCol);
        group.add(std::move(sym));
    }

    // Draw node label
    if (showLabel && !node.name.empty()) {
        auto* lbl = group.addNew<zr::Text>();
        lbl->text = node.name;
        lbl->silent = true;
        lbl->z = seriesModel.z() + 3;
        lbl->ecData.isSeriesLabel = true;
        lbl->style.fontFamily = ctx.ecModel.fontFamily();
        lbl->style.fontSize = labelFontSize;
        lbl->style.textFill = ctx.ecModel.textColor();
        lbl->style.hasTextFill = true;

        const bool isLeaf = node.children.empty() || node.collapsed;
        if (orient == "TB") {
            lbl->tx = node.x;
            lbl->ty = node.y + (isLeaf ? (symbolSize * 0.5f + 6.0f) : -(symbolSize * 0.5f + 6.0f));
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = isLeaf ? zr::TextVerticalAlign::Top : zr::TextVerticalAlign::Bottom;
        } else if (orient == "BT") {
            lbl->tx = node.x;
            lbl->ty = node.y + (isLeaf ? -(symbolSize * 0.5f + 6.0f) : (symbolSize * 0.5f + 6.0f));
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = isLeaf ? zr::TextVerticalAlign::Bottom : zr::TextVerticalAlign::Top;
        } else if (orient == "RL") {
            lbl->tx = node.x + (isLeaf ? -(symbolSize * 0.5f + 6.0f) : (symbolSize * 0.5f + 6.0f));
            lbl->ty = node.y;
            lbl->style.textAlign = isLeaf ? zr::TextAlign::Right : zr::TextAlign::Left;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        } else {
            // LR or radial
            lbl->tx = node.x + (isLeaf ? (symbolSize * 0.5f + 6.0f) : -(symbolSize * 0.5f + 6.0f));
            lbl->ty = node.y;
            lbl->style.textAlign = isLeaf ? zr::TextAlign::Left : zr::TextAlign::Right;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        }
    }

    if (!node.collapsed) {
        for (const auto& ch : node.children) {
            emitTreeRecursive(*ch, seriesModel, ctx, group, layoutMode, orient, edgeShape,
                              symbol, symbolSize, lineColor, lineWidth, showLabel, labelFontSize,
                              expandAndCollapse);
        }
    }
}

} // namespace

// ============================================================================
// 1. Tree Chart (echarts/src/chart/tree)
// ============================================================================
void renderTree(const SeriesModel& seriesModel, RenderContext& ctx) {
    const Option* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array() || rawData->empty()) return;

    auto root = Tree::fromOption(*rawData);
    const auto area = extendedSeriesRect(seriesModel, ctx);
    const std::string layoutMode = seriesModel.getString("layout", "orthogonal", true);
    const std::string orient = seriesModel.getString("orient", "LR", true);
    const std::string edgeShape = seriesModel.getString("edgeShape", "curve", true);
    const std::string symbol = seriesModel.getString("symbol", "emptyCircle", true);
    const float symbolSize = seriesModel.getFloat("symbolSize", 8.0f, true);
    const auto lineStyle = seriesModel.getModel("lineStyle");
    const zr::Color lineCol = lineStyle.getColor("color", true)
        .value_or(util::withAlpha(ctx.ecModel.axisLineColor(), 0.55f));
    const float lineW = lineStyle.getFloat("width", 1.5f, true);
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", true, true);
    const float labelFs = labelModel.getFloat("fontSize", 11.0f, true);
    const bool expandAndCollapse = seriesModel.getBool("expandAndCollapse", true, true);
    std::optional<int> initialDepth;
    if (seriesModel.has("initialTreeDepth", true)) {
        const int d = seriesModel.getInt("initialTreeDepth", -1, true);
        if (d >= 0) initialDepth = d;
    }
    applyTreeCollapseState(*root, seriesModel.seriesIndex(), ctx.ecModel, initialDepth);

    layout::computeTreeLayout(*root, area, layoutMode, orient);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-tree-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    if (root->name == "__root__" && root->children.size() == 1) {
        emitTreeRecursive(*root->children[0], seriesModel, ctx, *group, layoutMode, orient,
                          edgeShape, symbol, symbolSize, lineCol, lineW, showLabel, labelFs,
                          expandAndCollapse);
    } else {
        for (const auto& ch : root->children) {
            emitTreeRecursive(*ch, seriesModel, ctx, *group, layoutMode, orient,
                              edgeShape, symbol, symbolSize, lineCol, lineW, showLabel, labelFs,
                              expandAndCollapse);
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 2. Lines Chart (echarts/src/chart/lines — flight / flow / polyline routes)
// ============================================================================
void renderLines(const SeriesModel& seriesModel, RenderContext& ctx) {
    const Option* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array() || rawData->empty()) return;

    const std::string coordSys = seriesModel.coordinateSystem();
    const GeoCoord* geo = (coordSys == "geo") ? ctx.coordMgr.getGeo(seriesModel.geoIndex()) : nullptr;
    const auto cartOpt = (coordSys == "cartesian2d")
        ? ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex())
        : std::nullopt;
    if (!geo && !cartOpt) return;

    auto projectPt = [&](const Option& pt) -> std::optional<zr::Vec2> {
        if (!pt.is_array() || pt.size() < 2) return std::nullopt;
        auto x = util::tryToNumber(pt[0]);
        auto y = util::tryToNumber(pt[1]);
        if (!x || !y) return std::nullopt;
        if (geo) return geo->dataToPoint(*x, *y);
        if (cartOpt) return cartOpt->dataToPoint(*x, *y);
        return std::nullopt;
    };

    const bool polyline = seriesModel.getBool("polyline", false, true);
    const auto lineStyle = seriesModel.getModel("lineStyle");
    const zr::Color baseColor = lineStyle.getColor("color", true).value_or(seriesModel.data().seriesColor);
    const float lineWidth = lineStyle.getFloat("width", 1.8f, true);
    const float lineOpacity = lineStyle.getFloat("opacity", 0.75f, true);
    const float defaultCurveness = lineStyle.getFloat("curveness", 0.0f, true);
    const auto effectModel = seriesModel.getModel("effect");
    const bool showEffect = effectModel.getBool("show", false, true);
    const std::string effectSymbol = effectModel.getString("symbol", "circle", true);
    const float effectSize = effectModel.getFloat("symbolSize", 5.0f, true);
    const zr::Color effectCol = effectModel.getColor("color", true).value_or(baseColor);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-lines-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < rawData->size(); ++i) {
        const auto& item = (*rawData)[i];
        const Option* coordsOpt = nullptr;
        std::string itemName;
        zr::Color col = baseColor;
        float curveness = defaultCurveness;
        double val = 0.0;

        if (item.is_object()) {
            if (item.contains("coords") && item["coords"].is_array()) coordsOpt = &item["coords"];
            itemName = item.value("name", std::string{});
            if (item.contains("value")) {
                if (auto v = util::tryToNumber(item["value"])) val = *v;
            }
            if (item.contains("lineStyle") && item["lineStyle"].is_object()) {
                const auto& ls = item["lineStyle"];
                if (ls.contains("color") && ls["color"].is_string()) {
                    col = util::parseColor(ls["color"].get_ref<const std::string&>()).value_or(col);
                }
                curveness = ls.value("curveness", curveness);
            }
        } else if (item.is_array()) {
            coordsOpt = &item;
        }
        if (!coordsOpt || coordsOpt->size() < 2) continue;

        std::vector<zr::Vec2> pts;
        pts.reserve(coordsOpt->size());
        for (const auto& c : *coordsOpt) {
            if (auto p = projectPt(c)) pts.push_back(*p);
        }
        if (pts.size() < 2) continue;

        const std::string datumId = itemName.empty() ? ("line_" + std::to_string(i)) : itemName;

        if (polyline || pts.size() > 2 || std::abs(curveness) < 1e-4f) {
            auto* pl = group->addNew<zr::Polyline>();
            pl->points = pts;
            pl->z = seriesModel.z();
            pl->style.stroke = zr::Paint::solid(col);
            pl->style.lineWidth = lineWidth;
            pl->style.opacity = lineOpacity;
            pl->ecData.hasDatum = true;
            pl->ecData.seriesIndex = seriesModel.seriesIndex();
            pl->ecData.dataIndex = static_cast<int>(i);
            pl->ecData.dataId = datumId;
            pl->ecData.dataName = itemName;
            pl->ecData.seriesName = seriesModel.name();
            pl->ecData.value = val;
            applyDatumInteractionState(*pl, ctx, datumId, seriesModel.name(), col);

            if (showEffect) {
                const float t = std::clamp(ctx.animProgress, 0.0f, 1.0f);
                const std::size_t segIdx = (std::min)(pts.size() - 2,
                    static_cast<std::size_t>(t * static_cast<float>(pts.size() - 1)));
                const float localT = t * static_cast<float>(pts.size() - 1) - static_cast<float>(segIdx);
                const float ex = pts[segIdx].x + (pts[segIdx + 1].x - pts[segIdx].x) * localT;
                const float ey = pts[segIdx].y + (pts[segIdx + 1].y - pts[segIdx].y) * localT;
                if (auto sym = util::createSymbol(effectSymbol, ex, ey, effectSize, effectSize, effectCol)) {
                    sym->silent = true;
                    sym->z = seriesModel.z() + 2;
                    group->add(std::move(sym));
                }
            }
        } else {
            // Quadratic Bezier curved arc from pts[0] to pts[1]
            const zr::Vec2 p0 = pts[0];
            const zr::Vec2 p1 = pts[1];
            const float mx = (p0.x + p1.x) * 0.5f - (p0.y - p1.y) * curveness;
            const float my = (p0.y + p1.y) * 0.5f - (p1.x - p0.x) * curveness;

            auto* bz = group->addNew<zr::BezierCurve>();
            bz->x1 = p0.x; bz->y1 = p0.y;
            bz->cpx1 = p0.x + (mx - p0.x) * (2.0f / 3.0f);
            bz->cpy1 = p0.y + (my - p0.y) * (2.0f / 3.0f);
            bz->cpx2 = p1.x + (mx - p1.x) * (2.0f / 3.0f);
            bz->cpy2 = p1.y + (my - p1.y) * (2.0f / 3.0f);
            bz->x2 = p1.x; bz->y2 = p1.y;
            bz->z = seriesModel.z();
            bz->style.stroke = zr::Paint::solid(col);
            bz->style.lineWidth = lineWidth;
            bz->style.opacity = lineOpacity;
            bz->ecData.hasDatum = true;
            bz->ecData.seriesIndex = seriesModel.seriesIndex();
            bz->ecData.dataIndex = static_cast<int>(i);
            bz->ecData.dataId = datumId;
            bz->ecData.dataName = itemName;
            bz->ecData.seriesName = seriesModel.name();
            bz->ecData.value = val;
            applyDatumInteractionState(*bz, ctx, datumId, seriesModel.name(), col);

            if (showEffect) {
                const float t = 0.65f * std::clamp(ctx.animProgress, 0.1f, 1.0f);
                const float u = 1.0f - t;
                const float ex = u * u * p0.x + 2.0f * u * t * mx + t * t * p1.x;
                const float ey = u * u * p0.y + 2.0f * u * t * my + t * t * p1.y;
                if (auto sym = util::createSymbol(effectSymbol, ex, ey, effectSize, effectSize, effectCol)) {
                    sym->silent = true;
                    sym->z = seriesModel.z() + 2;
                    group->add(std::move(sym));
                }
            }
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 3. Parallel Chart (echarts/src/chart/parallel)
// ============================================================================
void renderParallel(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* parallel = ctx.coordMgr.getParallel(seriesModel.parallelIndex());
    if (!parallel || parallel->axes.empty()) return;

    const Option* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array() || rawData->empty()) return;

    const auto lineStyle = seriesModel.getModel("lineStyle");
    const zr::Color baseColor = lineStyle.getColor("color", true).value_or(seriesModel.data().seriesColor);
    const float lineWidth = lineStyle.getFloat("width", 1.8f, true);
    const float lineOpacity = lineStyle.getFloat("opacity", 0.55f, true);
    float smooth = 0.0f;
    if (const auto* sm = seriesModel.getRaw("smooth", true)) {
        if (sm->is_boolean()) smooth = sm->get<bool>() ? 0.3f : 0.0f;
        else if (sm->is_number()) smooth = std::clamp(sm->get<float>(), 0.0f, 1.0f);
    }

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-parallel-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < rawData->size(); ++i) {
        const auto& row = (*rawData)[i];
        const Option* arr = row.is_array() ? &row
            : (row.is_object() && row.contains("value") && row["value"].is_array() ? &row["value"] : nullptr);
        if (!arr) continue;

        std::vector<zr::Vec2> pts;
        pts.reserve(parallel->axes.size());
        double firstVal = 0.0;
        bool gotFirst = false;

        for (std::size_t ai = 0; ai < parallel->axes.size(); ++ai) {
            const auto& pa = parallel->axes[ai];
            if (pa.dim < 0 || static_cast<std::size_t>(pa.dim) >= arr->size()) continue;
            const auto& cell = (*arr)[static_cast<std::size_t>(pa.dim)];
            double val = 0.0;
            if (pa.axis->type() == AxisType::Category) {
                const auto* ord = static_cast<const OrdinalScale*>(pa.axis->scale());
                if (cell.is_string()) {
                    const int idx = ord->meta().getOrdinal(cell.get_ref<const std::string&>());
                    if (idx < 0) continue;
                    val = static_cast<double>(idx);
                } else if (auto n = util::tryToNumber(cell)) {
                    val = *n;
                } else {
                    continue;
                }
            } else if (auto n = util::tryToNumber(cell)) {
                val = *n;
            } else {
                continue;
            }
            if (!gotFirst) { firstVal = val; gotFirst = true; }
            pts.push_back(parallel->dataToPoint(ai, val));
        }

        if (pts.size() < 2) continue;

        zr::Color col = baseColor;
        if (row.is_object() && row.contains("lineStyle") && row["lineStyle"].is_object() &&
            row["lineStyle"].contains("color") && row["lineStyle"]["color"].is_string()) {
            col = util::parseColor(row["lineStyle"]["color"].get_ref<const std::string&>()).value_or(col);
        }

        const std::string datumId = (row.is_object() && row.contains("name") && row["name"].is_string())
            ? row["name"].get<std::string>()
            : ("p_" + std::to_string(i));

        auto* pl = group->addNew<zr::Polyline>();
        pl->points = std::move(pts);
        pl->smooth = smooth;
        pl->z = seriesModel.z();
        pl->style.stroke = zr::Paint::solid(col);
        pl->style.lineWidth = lineWidth;
        pl->style.opacity = lineOpacity;
        pl->ecData.hasDatum = true;
        pl->ecData.seriesIndex = seriesModel.seriesIndex();
        pl->ecData.dataIndex = static_cast<int>(i);
        pl->ecData.dataId = datumId;
        pl->ecData.dataName = datumId;
        pl->ecData.seriesName = seriesModel.name();
        pl->ecData.value = firstVal;
        applyDatumInteractionState(*pl, ctx, datumId, seriesModel.name(), col);
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 4. PictorialBar Chart (echarts/src/chart/bar/PictorialBarView.ts)
// ============================================================================
void renderPictorialBar(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const bool horizBase = cart.isHorizontalBase();
    const Axis* baseAxis = cart.getBaseAxis();
    const Axis* valAxis = cart.getOtherAxis();
    if (!baseAxis || !valAxis) return;

    const float bandW = baseAxis->getBandWidth();
    const float defaultBarW = std::clamp(bandW * 0.55f, 10.0f, 64.0f);
    const std::string defaultSymbol = seriesModel.getString("symbol", "roundRect", true);
    const bool symbolClip = seriesModel.getBool("symbolClip", false, true);
    const std::string symbolPosition = seriesModel.getString("symbolPosition", "start", true);
    const float symbolMargin = seriesModel.getFloat("symbolMargin", 2.0f, true);

    bool repeat = false;
    bool repeatFixed = false;
    int repeatCount = 0;
    if (const auto* rep = seriesModel.getRaw("symbolRepeat", true)) {
        if (rep->is_boolean()) repeat = rep->get<bool>();
        else if (rep->is_string() && *rep == "fixed") { repeat = true; repeatFixed = true; }
        else if (rep->is_number_integer()) { repeat = true; repeatCount = (std::max)(1, rep->get<int>()); }
    }

    float symW = defaultBarW;
    float symH = repeat ? 10.0f : defaultBarW;
    bool explicitSymH = false;
    if (const auto* ss = seriesModel.getRaw("symbolSize", true)) {
        if (ss->is_number()) {
            symW = symH = ss->get<float>();
            explicitSymH = true;
        } else if (ss->is_array() && ss->size() >= 2) {
            if ((*ss)[0].is_number()) symW = (*ss)[0].get<float>();
            else if ((*ss)[0].is_string()) symW = static_cast<float>(util::parsePercent((*ss)[0], bandW, defaultBarW));
            if ((*ss)[1].is_number()) { symH = (*ss)[1].get<float>(); explicitSymH = true; }
        }
    }

    const double baseZero = std::clamp(0.0, valAxis->scale()->min(), valAxis->scale()->max());
    const float basePx = valAxis->dataToCoord(baseZero);
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-pictorialbar-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut) continue;

        const double baseVal = horizBase ? item.dimValue(0) : item.dimValue(1);
        const double rawVal = horizBase ? item.dimValue(1) : item.dimValue(0);
        if (!std::isfinite(rawVal)) continue;

        const double animVal = baseZero + (rawVal - baseZero) * static_cast<double>(ctx.animProgress);
        const float centerPos = baseAxis->dataToCoord(baseVal);
        const float valPx = valAxis->dataToCoord(animVal);
        const float spanPx = std::abs(valPx - basePx);
        const float dir = (valPx >= basePx) ? 1.0f : -1.0f;

        std::string symType = defaultSymbol;
        if (item.rawItem.is_object() && item.rawItem.contains("symbol") && item.rawItem["symbol"].is_string()) {
            symType = item.rawItem["symbol"].get<std::string>();
        }
        const zr::Color col = item.visualColor.value_or(seriesModel.data().seriesColor);

        auto attachMeta = [&](zr::Displayable& el) {
            el.z = seriesModel.z();
            el.ecData.hasDatum = true;
            el.ecData.seriesIndex = seriesModel.seriesIndex();
            el.ecData.dataIndex = static_cast<int>(i);
            el.ecData.dataId = item.id;
            el.ecData.dataName = item.name;
            el.ecData.seriesName = sName;
            el.ecData.value = rawVal;
            applyDatumInteractionState(el, ctx, item.id, sName, col);
        };

        if (repeat) {
            const float unitStep = (std::max)(4.0f, (horizBase ? symH : symW) + symbolMargin);
            const float fullSpan = repeatFixed
                ? (horizBase ? cart.rect.height : cart.rect.width)
                : spanPx;
            const int count = repeatCount > 0
                ? repeatCount
                : (std::max)(1, static_cast<int>(std::floor(fullSpan / unitStep)));

            auto clipGrp = std::make_shared<zr::Group>();
            clipGrp->z = seriesModel.z();
            if (symbolClip) {
                if (horizBase) {
                    clipGrp->clipRect = zr::BoundingRect{
                        centerPos - symW * 0.6f, (std::min)(basePx, valPx),
                        symW * 1.2f, spanPx
                    };
                } else {
                    clipGrp->clipRect = zr::BoundingRect{
                        (std::min)(basePx, valPx), centerPos - symH * 0.6f,
                        spanPx, symH * 1.2f
                    };
                }
            }

            for (int k = 0; k < count; ++k) {
                const float offset = (static_cast<float>(k) + 0.5f) * unitStep;
                const float px = horizBase ? centerPos : (basePx + dir * offset);
                const float py = horizBase ? (basePx + dir * offset) : centerPos;
                if (auto sym = util::createSymbol(symType, px, py, symW, symH, col)) {
                    attachMeta(*sym);
                    clipGrp->add(std::move(sym));
                }
            }
            group->add(std::move(clipGrp));
        } else {
            // Single stretched or positioned symbol per bar
            const float w = horizBase ? symW : (explicitSymH ? symW : (std::max)(4.0f, spanPx));
            const float h = horizBase ? (explicitSymH ? symH : (std::max)(4.0f, spanPx)) : symH;
            float cx = centerPos;
            float cy = (basePx + valPx) * 0.5f;
            if (!horizBase) {
                cx = (basePx + valPx) * 0.5f;
                cy = centerPos;
            }
            if (symbolPosition == "end") {
                if (horizBase) cy = valPx;
                else cx = valPx;
            } else if (symbolPosition == "start" && explicitSymH) {
                if (horizBase) cy = basePx + dir * (h * 0.5f);
                else cx = basePx + dir * (w * 0.5f);
            }
            if (auto sym = util::createSymbol(symType, cx, cy, w, h, col)) {
                attachMeta(*sym);
                group->add(std::move(sym));
            }
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 5. ThemeRiver Chart (echarts/src/chart/themeRiver)
// ============================================================================
void renderThemeRiver(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* single = ctx.coordMgr.getSingleAxis(seriesModel.singleAxisIndex());
    if (!single || !single->axis) return;

    const Option* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array() || rawData->empty()) return;

    // Data format: [[time/x, value, layerName], ...]
    std::vector<std::string> layerOrder;
    std::unordered_map<std::string, std::size_t> layerIndex;
    std::map<double, std::vector<double>> timelineMap;

    for (const auto& row : *rawData) {
        if (!row.is_array() || row.size() < 3) continue;
        double xVal = 0.0;
        if (auto n = util::tryToNumber(row[0])) {
            xVal = *n;
        } else if (row[0].is_string()) {
            if (auto ed = CalendarCoord::parseDateToEpochDay(row[0].get<std::string>())) {
                xVal = static_cast<double>(*ed) * 86400000.0;
            } else {
                continue;
            }
        } else {
            continue;
        }
        auto yOpt = util::tryToNumber(row[1]);
        if (!yOpt) continue;
        const std::string layer = row[2].is_string() ? row[2].get<std::string>() : "layer";
        if (!ctx.ecModel.isLegendSelected(layer)) continue;

        auto it = layerIndex.find(layer);
        std::size_t li = 0;
        if (it == layerIndex.end()) {
            li = layerOrder.size();
            layerIndex[layer] = li;
            layerOrder.push_back(layer);
        } else {
            li = it->second;
        }
        auto& vals = timelineMap[xVal];
        if (vals.size() <= li) vals.resize(li + 1, 0.0);
        vals[li] = (std::max)(0.0, *yOpt);
    }

    if (layerOrder.empty() || timelineMap.size() < 2) return;

    const std::size_t numLayers = layerOrder.size();
    const std::size_t numTimes = timelineMap.size();
    std::vector<double> times;
    std::vector<std::vector<double>> matrix(numTimes, std::vector<double>(numLayers, 0.0));
    double maxStack = 0.0;

    std::size_t ti = 0;
    for (const auto& [t, vals] : timelineMap) {
        times.push_back(t);
        double sum = 0.0;
        for (std::size_t l = 0; l < vals.size() && l < numLayers; ++l) {
            matrix[ti][l] = vals[l];
            sum += vals[l];
        }
        maxStack = (std::max)(maxStack, sum);
        ++ti;
    }
    if (maxStack <= 0.0) return;

    // Silhouette centering baseline (mirrors ECharts themeRiverLayout.ts)
    const float availH = (std::max)(40.0f, single->rect.height * 0.78f);
    const float centerY = single->rect.y + single->rect.height * 0.46f;
    const float ky = availH / static_cast<float>(maxStack);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-themeriver-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", true, true);

    std::vector<double> cumBase(numTimes, 0.0);
    for (std::size_t t = 0; t < numTimes; ++t) {
        double sum = 0.0;
        for (std::size_t l = 0; l < numLayers; ++l) sum += matrix[t][l];
        cumBase[t] = -sum * 0.5;
    }

    for (std::size_t l = 0; l < numLayers; ++l) {
        std::vector<zr::Vec2> upper, lower;
        upper.reserve(numTimes);
        lower.reserve(numTimes);
        double totalLayerVal = 0.0;

        for (std::size_t t = 0; t < numTimes; ++t) {
            const float px = single->axis->dataToCoord(times[t]);
            const double y0 = cumBase[t];
            const double y1 = y0 + matrix[t][l] * static_cast<double>(ctx.animProgress);
            cumBase[t] = y1;
            totalLayerVal += matrix[t][l];
            lower.push_back({px, centerY + static_cast<float>(y0) * ky});
            upper.push_back({px, centerY + static_cast<float>(y1) * ky});
        }

        const zr::Color col = ctx.ecModel.getPaletteColor(l);
        auto* ribbon = group->addNew<zr::Polygon>();
        ribbon->points = upper;
        for (auto it = lower.rbegin(); it != lower.rend(); ++it) {
            ribbon->points.push_back(*it);
        }
        ribbon->z = seriesModel.z();
        ribbon->style.fill = zr::Paint::solid(util::withAlpha(col, 0.85f));
        ribbon->style.stroke = zr::Paint::solid(zr::Color::White);
        ribbon->style.lineWidth = 0.8f;
        ribbon->ecData.hasDatum = true;
        ribbon->ecData.seriesIndex = seriesModel.seriesIndex();
        ribbon->ecData.dataIndex = static_cast<int>(l);
        ribbon->ecData.dataId = layerOrder[l];
        ribbon->ecData.dataName = layerOrder[l];
        ribbon->ecData.seriesName = layerOrder[l];
        ribbon->ecData.value = totalLayerVal;
        applyDatumInteractionState(*ribbon, ctx, layerOrder[l], layerOrder[l], col);

        if (showLabel && !upper.empty()) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = layerOrder[l];
            lbl->tx = upper.front().x - 6.0f;
            lbl->ty = (upper.front().y + lower.front().y) * 0.5f;
            lbl->silent = true;
            lbl->z = seriesModel.z() + 2;
            lbl->ecData.isSeriesLabel = true;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = labelModel.getFloat("fontSize", 11.0f, true);
            lbl->style.textAlign = zr::TextAlign::Right;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = ctx.ecModel.textColor();
            lbl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 6. Chord Chart (ECharts 6.1.0 — echarts/src/chart/chord)
// ============================================================================
void renderChord(const SeriesModel& seriesModel, RenderContext& ctx) {
    const Option* nodesOpt = seriesModel.getRaw("data", true);
    if (!nodesOpt) nodesOpt = seriesModel.getRaw("nodes", true);
    const Option* linksOpt = seriesModel.getRaw("links", true);
    if (!linksOpt) linksOpt = seriesModel.getRaw("edges", true);
    if (!nodesOpt || !nodesOpt->is_array() || nodesOpt->empty()) return;

    GraphData graph = GraphData::fromOption(*nodesOpt, linksOpt ? *linksOpt : Option::array());
    if (graph.nodes.empty()) return;

    const bool hasTitle = ctx.showTitle && !ctx.ecModel.getComponents("title").empty();
    float cx = ctx.width * 0.5f;
    float cy = ctx.height * (hasTitle ? 0.54f : 0.5f);
    if (const auto* c = seriesModel.getRaw("center", true); c && c->is_array() && c->size() >= 2) {
        cx = static_cast<float>(util::parsePercent((*c)[0], ctx.width, cx));
        cy = static_cast<float>(util::parsePercent((*c)[1], ctx.height, cy));
    }

    const float minDim = (std::min)(ctx.width, ctx.height);
    float r0 = minDim * 0.34f;
    float r = minDim * 0.38f;
    if (const auto* rad = seriesModel.getRaw("radius", true)) {
        if (rad->is_array() && rad->size() >= 2) {
            r0 = static_cast<float>(util::parsePercent((*rad)[0], minDim * 0.5f, r0));
            r = static_cast<float>(util::parsePercent((*rad)[1], minDim * 0.5f, r));
        } else {
            r = static_cast<float>(util::parsePercent(*rad, minDim * 0.5f, r));
            r0 = r * 0.88f;
        }
    }
    if (r0 > r) std::swap(r0, r);

    const float startDeg = seriesModel.getFloat("startAngle", 90.0f, true);
    const bool clockwise = seriesModel.getBool("clockwise", true, true);
    const float padAngleRad = seriesModel.getFloat("padAngle", 3.0f, true) * kPi / 180.0f;
    const float minAngleRad = seriesModel.getFloat("minAngle", 2.0f, true) * kPi / 180.0f;

    layout::computeChordLayout(graph, -startDeg * kPi / 180.0f, clockwise, padAngleRad, minAngleRad);

    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        graph.nodes[i].color = ctx.ecModel.getPaletteColor(i);
        if (graph.nodes[i].rawItem.is_object() && graph.nodes[i].rawItem.contains("itemStyle") &&
            graph.nodes[i].rawItem["itemStyle"].is_object() &&
            graph.nodes[i].rawItem["itemStyle"].contains("color")) {
            graph.nodes[i].color = util::parseColor(
                graph.nodes[i].rawItem["itemStyle"].value("color", std::string{})).value_or(graph.nodes[i].color);
        }
    }

    const auto lineStyle = seriesModel.getModel("lineStyle");
    const std::string edgeColorMode = lineStyle.getString("color", "source", true);
    const float edgeOpacity = lineStyle.getFloat("opacity", 0.45f, true);
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", true, true);
    const float labelFs = labelModel.getFloat("fontSize", 11.5f, true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-chord-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    const float innerR = (std::max)(4.0f, r0 - 1.0f);
    const int sweepFlag = clockwise ? 1 : 0;

    // 1. Render chord ribbons (quadratic Bezier ribbons anchored at center)
    for (std::size_t ei = 0; ei < graph.edges.size(); ++ei) {
        const auto& e = graph.edges[ei];
        if (e.source < 0 || e.target < 0) continue;
        const auto& sn = graph.nodes[static_cast<std::size_t>(e.source)];
        const auto& tn = graph.nodes[static_cast<std::size_t>(e.target)];

        const float sx0 = cx + innerR * std::cos(e.srcStartAngle);
        const float sy0 = cy + innerR * std::sin(e.srcStartAngle);
        const float sx1 = cx + innerR * std::cos(e.srcEndAngle);
        const float sy1 = cy + innerR * std::sin(e.srcEndAngle);
        const float tx0 = cx + innerR * std::cos(e.dstStartAngle);
        const float ty0 = cy + innerR * std::sin(e.dstStartAngle);
        const float tx1 = cx + innerR * std::cos(e.dstEndAngle);
        const float ty1 = cy + innerR * std::sin(e.dstEndAngle);

        const int sLarge = std::abs(e.srcEndAngle - e.srcStartAngle) > kPi ? 1 : 0;
        const int tLarge = std::abs(e.dstEndAngle - e.dstStartAngle) > kPi ? 1 : 0;

        char buf[512];
        gUIkits::graphics::format_svg_path(buf, sizeof(buf),
            "M %.3f %.3f A %.3f %.3f 0 %d %d %.3f %.3f Q %.3f %.3f %.3f %.3f "
            "A %.3f %.3f 0 %d %d %.3f %.3f Q %.3f %.3f %.3f %.3f Z",
            sx0, sy0, innerR, innerR, sLarge, sweepFlag, sx1, sy1,
            cx, cy, tx0, ty0,
            innerR, innerR, tLarge, sweepFlag, tx1, ty1,
            cx, cy, sx0, sy0);

        zr::Color ribbonCol = sn.color;
        if (edgeColorMode == "target") ribbonCol = tn.color;
        else if (edgeColorMode == "gradient") ribbonCol = util::lerpColor(sn.color, tn.color, 0.5f);
        else if (auto parsed = util::parseColor(edgeColorMode)) ribbonCol = *parsed;

        auto* rib = group->addNew<zr::Path>();
        rib->d = buf;
        rib->bounds = {cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f};
        rib->z = seriesModel.z();
        rib->style.fill = zr::Paint::solid(util::withAlpha(ribbonCol, edgeOpacity));
        rib->ecData.hasDatum = true;
        rib->ecData.seriesIndex = seriesModel.seriesIndex();
        rib->ecData.dataIndex = static_cast<int>(ei);
        rib->ecData.dataId = sn.name + "->" + tn.name;
        rib->ecData.dataName = sn.name + " -> " + tn.name;
        rib->ecData.seriesName = seriesModel.name();
        rib->ecData.value = e.value;
        applyDatumInteractionState(*rib, ctx, rib->ecData.dataId, seriesModel.name(), ribbonCol);
    }

    // 2. Render node sectors + labels
    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& n = graph.nodes[i];
        auto* sec = group->addNew<zr::Sector>();
        sec->cx = cx;
        sec->cy = cy;
        sec->r0 = r0;
        sec->r = r;
        sec->startAngle = n.startAngle;
        sec->endAngle = n.startAngle + (n.endAngle - n.startAngle) * ctx.animProgress;
        sec->clockwise = clockwise;
        sec->z = seriesModel.z() + 2;
        sec->style.fill = zr::Paint::solid(n.color);
        sec->style.stroke = zr::Paint::solid(zr::Color::White);
        sec->style.lineWidth = 1.0f;
        sec->ecData.hasDatum = true;
        sec->ecData.seriesIndex = seriesModel.seriesIndex();
        sec->ecData.dataIndex = n.index;
        sec->ecData.dataId = n.id;
        sec->ecData.dataName = n.name;
        sec->ecData.seriesName = n.name;
        sec->ecData.value = n.value;
        applyDatumInteractionState(*sec, ctx, n.id, n.name, n.color);

        if (showLabel && !n.name.empty()) {
            const float midA = (n.startAngle + n.endAngle) * 0.5f;
            const float lx = cx + (r + 12.0f) * std::cos(midA);
            const float ly = cy + (r + 12.0f) * std::sin(midA);
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = n.name;
            lbl->tx = lx;
            lbl->ty = ly;
            lbl->silent = true;
            lbl->z = seriesModel.z() + 3;
            lbl->ecData.isSeriesLabel = true;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = labelFs;
            const float ca = std::cos(midA);
            lbl->style.textAlign = ca > 0.25f ? zr::TextAlign::Left
                                 : (ca < -0.25f ? zr::TextAlign::Right : zr::TextAlign::Center);
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = ctx.ecModel.textColor();
            lbl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

} // namespace gChart::chart
