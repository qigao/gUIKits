#include "gChart/chart/charts.h"
#include "gChart/component/components.h"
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

namespace gChart::chart {

void applyDatumInteractionState(zr::Displayable& el,
                                const RenderContext& ctx,
                                const std::string& itemId,
                                const std::string& seriesName,
                                const zr::Color& baseColor) {
    // Configure emphasis & select overrides (mirrors ECharts states)
    zr::StyleOverride emphasis;
    emphasis.fill = zr::Paint::solid(util::liftColor(baseColor, 0.12f));
    emphasis.stroke = zr::Paint::solid(ctx.ecModel.getPaletteColor(0));
    emphasis.lineWidth = 2.4f;
    el.setState("emphasis", emphasis);

    zr::StyleOverride sel;
    sel.stroke = zr::Paint::solid(ctx.ecModel.axisLineColor());
    sel.lineWidth = 2.2f;
    el.setState("select", sel);

    if (ctx.selected && !ctx.selected->id.empty() && ctx.selected->id == itemId &&
        (ctx.selected->series.empty() || ctx.selected->series == seriesName)) {
        el.addState("select");
    }
    if (ctx.hovered && ctx.hovered->id == itemId &&
        (ctx.hovered->seriesName.empty() || ctx.hovered->seriesName == seriesName)) {
        el.addState("emphasis");
    }
}

void renderSeries(const SeriesModel& seriesModel, RenderContext& ctx) {
    if (!seriesModel.visible) return;
    const auto& t = seriesModel.subType();
    if (t == "bar") renderBar(seriesModel, ctx);
    else if (t == "line") renderLine(seriesModel, ctx);
    else if (t == "scatter") renderScatter(seriesModel, ctx, false);
    else if (t == "effectScatter") renderScatter(seriesModel, ctx, true);
    else if (t == "pie") renderPie(seriesModel, ctx);
    else if (t == "radar") renderRadar(seriesModel, ctx);
    else if (t == "boxplot") renderBoxplot(seriesModel, ctx);
    else if (t == "candlestick" || t == "k" || t == "ohlc") renderCandlestick(seriesModel, ctx);
    else if (t == "heatmap") renderHeatmap(seriesModel, ctx);
    else if (t == "funnel") renderFunnel(seriesModel, ctx);
    else if (t == "gauge") renderGauge(seriesModel, ctx);
    else if (t == "treemap") renderTreemap(seriesModel, ctx);
    else if (t == "sunburst") renderSunburst(seriesModel, ctx);
    else if (t == "sankey") renderSankey(seriesModel, ctx);
    else if (t == "graph") renderGraph(seriesModel, ctx);
    else if (t == "map") renderMap(seriesModel, ctx);
    else if (t == "custom") renderCustom(seriesModel, ctx);
    else if (t == "tree") renderTree(seriesModel, ctx);
    else if (t == "lines") renderLines(seriesModel, ctx);
    else if (t == "parallel") renderParallel(seriesModel, ctx);
    else if (t == "pictorialBar") renderPictorialBar(seriesModel, ctx);
    else if (t == "themeRiver") renderThemeRiver(seriesModel, ctx);
    else if (t == "chord") renderChord(seriesModel, ctx);
}

void renderBar(const SeriesModel& seriesModel, RenderContext& ctx) {
    // Polar bar support
    if (seriesModel.coordinateSystem() == "polar") {
        const auto* polar = ctx.coordMgr.getPolar(seriesModel.polarIndex());
        if (!polar || !polar->radiusAxis || !polar->angleAxis) return;
        auto group = std::make_shared<zr::Group>();
        group->id = "ec-polar-bar-" + std::to_string(seriesModel.seriesIndex());
        group->z = seriesModel.z();

        const bool radialCategory = polar->radiusAxis->type() == AxisType::Category;
        const bool roundCap = seriesModel.getBool("roundCap", false, true);
        const bool showBg = seriesModel.getBool("showBackground", false, true);
        const zr::Color bgCol = seriesModel.getModel("backgroundStyle").getColor("color", true)
            .value_or(zr::Color(0.71f, 0.71f, 0.71f, 0.18f));
        const std::size_t n = seriesModel.data().count();
        for (std::size_t i = 0; i < n; ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut) continue;
            const double rawVal = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
            if (!std::isfinite(rawVal)) continue;
            const double baseVal = item.isStacked ? item.stackBase : 0.0;
            const double topVal = item.isStacked ? item.stackResult : rawVal;
            const zr::Color col = item.visualColor.value_or(seriesModel.data().seriesColor);

            if (showBg && !item.isStacked) {
                auto* bg = group->addNew<zr::Sector>();
                bg->cx = polar->cx; bg->cy = polar->cy;
                bg->clockwise = polar->clockwise;
                bg->silent = true;
                bg->z = seriesModel.z() - 1;
                if (radialCategory) {
                    const float band = polar->radiusAxis->getBandWidth();
                    const float rc = polar->radiusAxis->dataToCoord(static_cast<double>(i));
                    bg->r0 = (std::max)(0.0f, rc - band * 0.35f);
                    bg->r = rc + band * 0.35f;
                    bg->startAngle = polar->startAngle;
                    bg->endAngle = polar->startAngle + (polar->clockwise ? 6.28318530718f : -6.28318530718f);
                } else {
                    const float band = polar->angleAxis->getBandWidth();
                    const float ac = polar->angleAxis->dataToCoord(static_cast<double>(i));
                    bg->r0 = polar->r0;
                    bg->r = polar->r;
                    bg->startAngle = ac - band * 0.35f;
                    bg->endAngle = ac + band * 0.35f;
                }
                bg->style.fill = zr::Paint::solid(bgCol);
            }

            auto* sec = group->addNew<zr::Sector>();
            sec->cx = polar->cx; sec->cy = polar->cy;
            sec->clockwise = polar->clockwise;
            sec->z = seriesModel.z();
            if (radialCategory) {
                const float band = polar->radiusAxis->getBandWidth();
                const float rc = polar->radiusAxis->dataToCoord(static_cast<double>(i));
                sec->r0 = (std::max)(0.0f, rc - band * 0.35f);
                sec->r = rc + band * 0.35f;
                const float aBase = polar->angleAxis->dataToCoord(baseVal);
                const float aTop = polar->angleAxis->dataToCoord(topVal);
                sec->startAngle = aBase;
                sec->endAngle = aBase + (aTop - aBase) * ctx.animProgress;
                if (roundCap) sec->cornerRadius = (sec->r - sec->r0) * 0.45f;
            } else {
                const float band = polar->angleAxis->getBandWidth();
                const float ac = polar->angleAxis->dataToCoord(static_cast<double>(i));
                const float rBase = polar->radiusAxis->dataToCoord(baseVal);
                const float rTop = polar->radiusAxis->dataToCoord(topVal);
                sec->r0 = (std::max)(polar->r0, (std::min)(rBase, rTop));
                sec->r = sec->r0 + std::abs(rTop - rBase) * ctx.animProgress;
                sec->startAngle = ac - band * 0.35f;
                sec->endAngle = ac + band * 0.35f;
                if (roundCap) sec->cornerRadius = (sec->r - sec->r0) * 0.25f;
            }
            sec->style.fill = zr::Paint::solid(col);
            sec->ecData.hasDatum = true;
            sec->ecData.seriesIndex = seriesModel.seriesIndex();
            sec->ecData.dataIndex = static_cast<int>(i);
            sec->ecData.dataId = item.id;
            sec->ecData.dataName = item.name;
            sec->ecData.seriesName = seriesModel.name();
            sec->ecData.value = rawVal;
            applyDatumInteractionState(*sec, ctx, item.id, seriesModel.name(), col);
        }
        ctx.storage.addRoot(group);
        return;
    }

    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const auto layoutMap = layout::computeBarGridLayout(ctx.ecModel, cart);
    auto itLay = layoutMap.find(seriesModel.seriesIndex());
    if (itLay == layoutMap.end()) return;
    const auto colLayout = itLay->second;

    const bool vertical = cart.isHorizontalBase();
    const bool showBg = seriesModel.getBool("showBackground", false, true);
    const auto itemStyle = seriesModel.getModel("itemStyle");
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", false, true);

    const auto bgStyle = seriesModel.getModel("backgroundStyle");
    const zr::Color bgColor = bgStyle.getColor("color", true).value_or(zr::Color(0.71f, 0.71f, 0.71f, 0.18f));
    const float barMinH = (std::max)(1.0f, seriesModel.getFloat("barMinHeight", 1.0f, true));

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-bar-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut) continue;
        const double rawVal = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
        if (!std::isfinite(rawVal)) continue;

        const double baseVal = item.isStacked ? item.stackBase : 0.0;
        const double topVal = item.isStacked ? item.stackResult : rawVal;
        const double animTop = baseVal + (topVal - baseVal) * static_cast<double>(ctx.animProgress);
        const double catIdx = item.values.size() >= 2 ? item.values[0] : static_cast<double>(i);

        const zr::Color col = item.visualColor.value_or(seriesModel.data().seriesColor);
        const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

        if (vertical) {
            const float cx = cart.xAxis->dataToCoord(catIdx) + colLayout.offset;
            const float yBase = cart.yAxis->dataToCoord(baseVal);
            const float yTip = cart.yAxis->dataToCoord(animTop);
            const float rx = cx - colLayout.width * 0.5f;
            float bh = std::abs(yTip - yBase);
            if (rawVal != 0.0 && bh < barMinH) bh = barMinH;
            bh = (std::max)(1.0f, bh);
            const float ry = rawVal >= 0.0 ? (yBase - bh) : yBase;

            if (showBg) {
                auto* bg = group->addNew<zr::Rect>();
                bg->rx = rx; bg->ry = cart.rect.y;
                bg->width = colLayout.width; bg->height = cart.rect.height;
                if (bgStyle.has("borderRadius", true)) {
                    bg->r = util::parseBorderRadius(*bgStyle.getRaw("borderRadius", true), 0.0f);
                }
                bg->silent = true; bg->z = 1;
                bg->style.fill = zr::Paint::solid(bgColor);
            }

            auto* bar = group->addNew<zr::Rect>();
            bar->rx = rx; bar->ry = ry;
            bar->width = colLayout.width; bar->height = bh;
            if (itemStyle.has("borderRadius", true)) {
                bar->r = util::parseBorderRadius(*itemStyle.getRaw("borderRadius", true), 0.0f);
            } else {
                // Default ECharts-like crisp exposed end rounding (also ensures FillPathCommand)
                if (rawVal >= 0.0) bar->r = {4.0f, 4.0f, 0.0f, 0.0f};
                else bar->r = {0.0f, 0.0f, 4.0f, 4.0f};
            }
            bar->z = seriesModel.z();
            bar->style.fill = zr::Paint::solid(col);
            if (const float sb = itemStyle.getFloat("shadowBlur", 0.0f, true); sb > 0.0f) {
                bar->style.shadowBlur = sb;
                bar->style.shadowOffsetX = itemStyle.getFloat("shadowOffsetX", 0.0f, true);
                bar->style.shadowOffsetY = itemStyle.getFloat("shadowOffsetY", 2.0f, true);
                bar->style.shadowColor = itemStyle.getColor("shadowColor", true)
                    .value_or(zr::Color(0.0f, 0.0f, 0.0f, 0.25f));
            }
            bar->ecData.hasDatum = true;
            bar->ecData.seriesIndex = seriesModel.seriesIndex();
            bar->ecData.dataIndex = static_cast<int>(i);
            bar->ecData.dataId = item.id;
            bar->ecData.dataName = item.name;
            bar->ecData.seriesName = sName;
            bar->ecData.value = rawVal;
            applyDatumInteractionState(*bar, ctx, item.id, sName, col);

            if (ctx.ecModel.decalEnabled() || itemStyle.has("decal", true)) {
                util::emitDecalOverlay(*group, {rx, ry, colLayout.width, bh},
                                       seriesModel.seriesIndex(), zr::Color::White,
                                       seriesModel.z() + 1, itemStyle.getRaw("decal", true));
            }

            if (showLabel) {
                std::string text = util::formatNumber(rawVal, 1);
                if (const std::string fmt = labelModel.getString("formatter", "", true); !fmt.empty()) {
                    text = util::formatTemplate(fmt, sName, item.name, text);
                }
                const std::string pos = labelModel.getString("position", rawVal >= 0.0 ? "top" : "bottom", true);
                zr::Style ls;
                ls.fontFamily = ctx.ecModel.fontFamily();
                ls.fontSize = labelModel.getFloat("fontSize", 11.0f, true);
                ls.textAlign = zr::TextAlign::Center;
                float lx = cx;
                float ly = rawVal >= 0.0 ? (ry - 4.0f) : (ry + bh + 4.0f);
                if (pos == "inside" || pos == "insideTop" || pos == "insideBottom") {
                    ls.textVerticalAlign = pos == "insideTop" ? zr::TextVerticalAlign::Top
                                         : (pos == "insideBottom" ? zr::TextVerticalAlign::Bottom
                                                                  : zr::TextVerticalAlign::Middle);
                    ly = pos == "insideTop" ? (ry + 4.0f)
                       : (pos == "insideBottom" ? (ry + bh - 4.0f) : (ry + bh * 0.5f));
                    ls.textFill = labelModel.getColor("color", true).value_or(zr::Color::White);
                } else if (pos == "bottom") {
                    ls.textVerticalAlign = zr::TextVerticalAlign::Top;
                    ly = ry + bh + 4.0f;
                    ls.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
                } else {
                    ls.textVerticalAlign = rawVal >= 0.0 ? zr::TextVerticalAlign::Bottom : zr::TextVerticalAlign::Top;
                    ls.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
                }
                ls.hasTextFill = true;
                util::emitRichOrPlainText(*group, text, lx, ly,
                    ls, seriesModel.z() + 2, labelModel.getRaw("rich", true), true);
            }
        } else {
            // Horizontal bar (Y is category, X is value)
            const float cy = cart.yAxis->dataToCoord(catIdx) + colLayout.offset;
            const float xBase = cart.xAxis->dataToCoord(baseVal);
            const float xTip = cart.xAxis->dataToCoord(animTop);
            const float rx = (std::min)(xBase, xTip);
            const float ry = cy - colLayout.width * 0.5f;
            const float bw = (std::max)(1.0f, std::abs(xTip - xBase));

            if (showBg) {
                auto* bg = group->addNew<zr::Rect>();
                bg->rx = cart.rect.x; bg->ry = ry;
                bg->width = cart.rect.width; bg->height = colLayout.width;
                bg->silent = true; bg->z = 1;
                bg->style.fill = zr::Paint::solid(zr::Color(0.71f, 0.71f, 0.71f, 0.18f));
            }

            auto* bar = group->addNew<zr::Rect>();
            bar->rx = rx; bar->ry = ry;
            bar->width = bw; bar->height = colLayout.width;
            if (itemStyle.has("borderRadius", true)) {
                bar->r = util::parseBorderRadius(*itemStyle.getRaw("borderRadius", true), 0.0f);
            } else {
                if (rawVal >= 0.0) bar->r = {0.0f, 4.0f, 4.0f, 0.0f};
                else bar->r = {4.0f, 0.0f, 0.0f, 4.0f};
            }
            bar->z = seriesModel.z();
            bar->style.fill = zr::Paint::solid(col);
            if (const float sb = itemStyle.getFloat("shadowBlur", 0.0f, true); sb > 0.0f) {
                bar->style.shadowBlur = sb;
                bar->style.shadowOffsetX = itemStyle.getFloat("shadowOffsetX", 0.0f, true);
                bar->style.shadowOffsetY = itemStyle.getFloat("shadowOffsetY", 2.0f, true);
                bar->style.shadowColor = itemStyle.getColor("shadowColor", true)
                    .value_or(zr::Color(0.0f, 0.0f, 0.0f, 0.25f));
            }
            bar->ecData.hasDatum = true;
            bar->ecData.seriesIndex = seriesModel.seriesIndex();
            bar->ecData.dataIndex = static_cast<int>(i);
            bar->ecData.dataId = item.id;
            bar->ecData.dataName = item.name;
            bar->ecData.seriesName = sName;
            bar->ecData.value = rawVal;
            applyDatumInteractionState(*bar, ctx, item.id, sName, col);

            if (ctx.ecModel.decalEnabled() || itemStyle.has("decal", true)) {
                util::emitDecalOverlay(*group, {rx, ry, bw, colLayout.width},
                                       seriesModel.seriesIndex(), zr::Color::White,
                                       seriesModel.z() + 1, itemStyle.getRaw("decal", true));
            }

            if (showLabel) {
                std::string text = util::formatNumber(rawVal, 1);
                if (const std::string fmt = labelModel.getString("formatter", "", true); !fmt.empty()) {
                    text = util::formatTemplate(fmt, sName, item.name, text);
                }
                const std::string pos = labelModel.getString("position", rawVal >= 0.0 ? "right" : "left", true);
                zr::Style ls;
                ls.fontFamily = ctx.ecModel.fontFamily();
                ls.fontSize = labelModel.getFloat("fontSize", 11.0f, true);
                ls.textVerticalAlign = zr::TextVerticalAlign::Middle;
                float lx = rx + bw + 5.0f;
                if (pos == "inside" || pos == "insideLeft" || pos == "insideRight") {
                    ls.textAlign = pos == "insideLeft" ? zr::TextAlign::Left
                                 : (pos == "insideRight" ? zr::TextAlign::Right : zr::TextAlign::Center);
                    lx = pos == "insideLeft" ? (rx + 5.0f)
                       : (pos == "insideRight" ? (rx + bw - 5.0f) : (rx + bw * 0.5f));
                    ls.textFill = labelModel.getColor("color", true).value_or(zr::Color::White);
                } else if (pos == "left") {
                    ls.textAlign = zr::TextAlign::Right;
                    lx = rx - 5.0f;
                    ls.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
                } else {
                    ls.textAlign = zr::TextAlign::Left;
                    ls.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
                }
                ls.hasTextFill = true;
                util::emitRichOrPlainText(*group, text, lx, cy,
                    ls, seriesModel.z() + 2, labelModel.getRaw("rich", true), true);
            }
        }
    }

    ctx.storage.addRoot(group);
    component::renderMarkers(ctx, seriesModel, cart);
}

void renderLine(const SeriesModel& seriesModel, RenderContext& ctx) {
    // Polar line chart support (e.g. rose/spiral curves on coordinateSystem: "polar")
    if (seriesModel.coordinateSystem() == "polar") {
        const auto* polar = ctx.coordMgr.getPolar(seriesModel.polarIndex());
        if (!polar || !polar->radiusAxis || !polar->angleAxis) return;
        const zr::Color sColor = seriesModel.data().seriesColor;
        const auto lineStyle = seriesModel.getModel("lineStyle");
        const float lineW = lineStyle.getFloat("width", 2.0f, true);
        const bool showSymbol = seriesModel.getBool("showSymbol", true, true);
        const std::string symType = seriesModel.data().seriesSymbol;
        const float symSz = seriesModel.data().seriesSymbolSize;

        auto group = std::make_shared<zr::Group>();
        group->id = "ec-polar-line-" + std::to_string(seriesModel.seriesIndex());
        group->z = seriesModel.z();

        std::vector<zr::Vec2> pts;
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut) continue;
            const double rVal = item.values.size() >= 2 ? item.values[0] : item.primaryValue();
            const double aVal = item.values.size() >= 2 ? item.values[1] : static_cast<double>(i);
            if (!std::isfinite(rVal) || !std::isfinite(aVal)) continue;
            const zr::Vec2 p = polar->dataToPoint(rVal * ctx.animProgress, aVal);
            pts.push_back(p);
            if (showSymbol && symType != "none") {
                if (auto el = util::createSymbol(symType, p.x, p.y, symSz, symSz,
                                                 item.visualColor.value_or(sColor))) {
                    el->z = seriesModel.z() + 2;
                    el->ecData.hasDatum = true;
                    el->ecData.seriesIndex = seriesModel.seriesIndex();
                    el->ecData.dataIndex = static_cast<int>(i);
                    el->ecData.dataId = item.id;
                    el->ecData.dataName = item.name;
                    el->ecData.seriesName = seriesModel.name();
                    el->ecData.value = rVal;
                    applyDatumInteractionState(*el, ctx, item.id, seriesModel.name(), sColor);
                    group->add(std::move(el));
                }
            }
        }
        if (pts.size() >= 2) {
            auto* pl = group->addNew<zr::Polyline>();
            pl->points = std::move(pts);
            pl->silent = true;
            pl->z = seriesModel.z() + 1;
            pl->style.stroke = zr::Paint::solid(lineStyle.getColor("color", true).value_or(sColor));
            pl->style.lineWidth = lineW;
        }
        ctx.storage.addRoot(group);
        return;
    }

    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const zr::Color sColor = seriesModel.data().seriesColor;
    const auto lineStyle = seriesModel.getModel("lineStyle");
    const float lineW = lineStyle.getFloat("width", 2.2f, true);
    const bool hasArea = seriesModel.has("areaStyle", true) && !seriesModel.getRaw("areaStyle", true)->is_null();
    const auto areaStyle = seriesModel.getModel("areaStyle");
    const bool showSymbol = seriesModel.getBool("showSymbol", true, true);
    const bool connectNulls = seriesModel.getBool("connectNulls", false, true);
    const auto endLabelModel = seriesModel.getModel("endLabel");
    const bool showEndLabel = endLabelModel.getBool("show", false, true);
    const std::string symbolType = seriesModel.data().seriesSymbol;
    const float symbolSize = seriesModel.data().seriesSymbolSize;
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    float smooth = 0.0f;
    if (const auto* sm = seriesModel.getRaw("smooth", true)) {
        if (sm->is_boolean()) smooth = sm->get<bool>() ? 0.45f : 0.0f;
        else if (sm->is_number()) smooth = std::clamp(sm->get<float>(), 0.0f, 1.0f);
    }
    const std::string stepMode = seriesModel.has("step", true)
        ? (seriesModel.getRaw("step", true)->is_boolean()
            ? (seriesModel.getBool("step", false, true) ? "end" : "")
            : seriesModel.getString("step", "", true))
        : "";

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-line-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    struct Segment {
        std::vector<zr::Vec2> pts;
        std::vector<zr::Vec2> basePts;
    };
    std::vector<Segment> segments;
    segments.emplace_back();
    struct PtMeta { int idx; zr::Vec2 pt; double rawVal; };
    std::vector<PtMeta> metas;

    const float baselineY = cart.yAxis->dataToCoord(0.0);
    const std::string areaOrigin = areaStyle.getString("origin", "auto", true);
    float clampedBaselineY = std::clamp(baselineY, cart.rect.y, cart.rect.bottom());
    if (areaOrigin == "start") clampedBaselineY = cart.rect.bottom();
    else if (areaOrigin == "end") clampedBaselineY = cart.rect.y;

    std::vector<float> lineDash;
    if (const auto* lt = lineStyle.getRaw("type", true)) {
        if (lt->is_string()) {
            const auto& ts = lt->get_ref<const std::string&>();
            if (ts == "dashed") lineDash = {6.0f, 4.0f};
            else if (ts == "dotted") lineDash = {2.0f, 3.0f};
        } else if (lt->is_array()) {
            for (const auto& d : *lt) {
                if (d.is_number()) lineDash.push_back(d.get<float>());
            }
        }
    }

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut) continue;
        const double xVal = item.values.size() >= 2 ? item.values[0] : static_cast<double>(i);
        const double rawVal = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
        if (!std::isfinite(rawVal)) {
            if (!connectNulls && !segments.back().pts.empty()) {
                segments.emplace_back();
            }
            continue;
        }

        const double yVal = item.isStacked ? item.stackResult : rawVal;
        const double bVal = item.isStacked ? item.stackBase : 0.0;
        const float px = cart.xAxis->dataToCoord(xVal);
        const float targetY = cart.yAxis->dataToCoord(yVal);
        const float baseY = item.isStacked ? cart.yAxis->dataToCoord(bVal) : clampedBaselineY;
        const float py = baseY + (targetY - baseY) * ctx.animProgress;

        auto& seg = segments.back();
        if (!stepMode.empty() && !seg.pts.empty()) {
            const zr::Vec2 prev = seg.pts.back();
            const zr::Vec2 prevBase = seg.basePts.back();
            if (stepMode == "start") {
                seg.pts.push_back({prev.x, py});
                seg.basePts.push_back({prevBase.x, baseY});
            } else if (stepMode == "middle") {
                const float mx = (prev.x + px) * 0.5f;
                seg.pts.push_back({mx, prev.y});
                seg.pts.push_back({mx, py});
                seg.basePts.push_back({mx, prevBase.y});
                seg.basePts.push_back({mx, baseY});
            } else {
                seg.pts.push_back({px, prev.y});
                seg.basePts.push_back({px, prevBase.y});
            }
        }
        seg.pts.push_back({px, py});
        seg.basePts.push_back({px, baseY});
        metas.push_back({static_cast<int>(i), {px, py}, rawVal});
    }

    // ECharts large-dataset downsampling (sampling: "lttb" | "average" | "max" | "min" | "sum")
    const std::string samplingMode = seriesModel.getString("sampling", "", true);
    const std::size_t sampleBudget = (std::max)(static_cast<std::size_t>(16),
                                                static_cast<std::size_t>(std::ceil(cart.rect.width)));
    if (!samplingMode.empty() && stepMode.empty()) {
        for (auto& seg : segments) {
            const std::size_t n = seg.pts.size();
            if (n <= sampleBudget || sampleBudget < 3) continue;
            std::vector<zr::Vec2> outPts;
            std::vector<zr::Vec2> outBase;
            outPts.reserve(sampleBudget);
            outBase.reserve(sampleBudget);

            if (samplingMode == "lttb") {
                // Largest-Triangle-Three-Buckets (exact ECharts dataSample.ts LTTB algorithm)
                outPts.push_back(seg.pts.front());
                outBase.push_back(seg.basePts.front());
                const double every = static_cast<double>(n - 2) / static_cast<double>(sampleBudget - 2);
                std::size_t a = 0;
                for (std::size_t i = 0; i < sampleBudget - 2; ++i) {
                    const std::size_t avgStart = (std::min)(n - 1, static_cast<std::size_t>(std::floor((i + 1) * every)) + 1);
                    const std::size_t avgEnd = (std::min)(n, static_cast<std::size_t>(std::floor((i + 2) * every)) + 1);
                    double avgX = 0.0, avgY = 0.0;
                    const std::size_t avgLen = (std::max)(static_cast<std::size_t>(1), avgEnd - avgStart);
                    for (std::size_t k = avgStart; k < avgEnd; ++k) {
                        avgX += seg.pts[k].x;
                        avgY += seg.pts[k].y;
                    }
                    avgX /= static_cast<double>(avgLen);
                    avgY /= static_cast<double>(avgLen);

                    const std::size_t rangeOff = (std::min)(n - 1, static_cast<std::size_t>(std::floor(i * every)) + 1);
                    const std::size_t rangeTo = (std::min)(n - 1, static_cast<std::size_t>(std::floor((i + 1) * every)) + 1);
                    const double ax = seg.pts[a].x;
                    const double ay = seg.pts[a].y;
                    double maxArea = -1.0;
                    std::size_t bestIdx = rangeOff;
                    for (std::size_t k = rangeOff; k < rangeTo; ++k) {
                        const double area = std::abs((ax - avgX) * (seg.pts[k].y - ay) -
                                                     (ax - seg.pts[k].x) * (avgY - ay));
                        if (area > maxArea) {
                            maxArea = area;
                            bestIdx = k;
                        }
                    }
                    outPts.push_back(seg.pts[bestIdx]);
                    outBase.push_back(seg.basePts[bestIdx]);
                    a = bestIdx;
                }
                outPts.push_back(seg.pts.back());
                outBase.push_back(seg.basePts.back());
            } else {
                const std::size_t step = (std::max)(static_cast<std::size_t>(2), n / sampleBudget);
                for (std::size_t i = 0; i < n; i += step) {
                    const std::size_t end = (std::min)(n, i + step);
                    if (samplingMode == "max" || samplingMode == "min") {
                        // In screen Y coordinates, smaller Y = higher data value ("max"), larger Y = lower ("min")
                        std::size_t best = i;
                        for (std::size_t k = i + 1; k < end; ++k) {
                            if (samplingMode == "max" ? (seg.pts[k].y < seg.pts[best].y)
                                                      : (seg.pts[k].y > seg.pts[best].y)) {
                                best = k;
                            }
                        }
                        outPts.push_back(seg.pts[best]);
                        outBase.push_back(seg.basePts[best]);
                    } else {
                        // "average" or fallback bucket centroid
                        float sx = 0.0f, sy = 0.0f, sb = 0.0f;
                        const float cnt = static_cast<float>(end - i);
                        for (std::size_t k = i; k < end; ++k) {
                            sx += seg.pts[k].x;
                            sy += seg.pts[k].y;
                            sb += seg.basePts[k].y;
                        }
                        outPts.push_back({sx / cnt, sy / cnt});
                        outBase.push_back({sx / cnt, sb / cnt});
                    }
                }
            }
            seg.pts = std::move(outPts);
            seg.basePts = std::move(outBase);
        }
        if (metas.size() > sampleBudget) {
            std::vector<PtMeta> sampledMetas;
            const std::size_t stride = (std::max)(static_cast<std::size_t>(2), metas.size() / sampleBudget);
            for (std::size_t i = 0; i < metas.size(); i += stride) sampledMetas.push_back(metas[i]);
            metas = std::move(sampledMetas);
        }
    }

    for (const auto& seg : segments) {
        if (hasArea && seg.pts.size() >= 2) {
            auto* area = group->addNew<zr::Polygon>();
            area->points = seg.pts;
            for (auto it = seg.basePts.rbegin(); it != seg.basePts.rend(); ++it) {
                area->points.push_back(*it);
            }
            area->silent = true;
            area->z = seriesModel.z();
            const float areaOpacity = areaStyle.getFloat("opacity", 0.25f, true);
            const zr::Color areaCol = areaStyle.getColor("color", true).value_or(sColor);
            area->style.fill = zr::Paint::solid(util::withAlpha(areaCol, areaOpacity));
        }

        if (seg.pts.size() >= 2) {
            auto* line = group->addNew<zr::Polyline>();
            line->points = seg.pts;
            line->smooth = stepMode.empty() ? smooth : 0.0f;
            line->silent = true;
            line->z = seriesModel.z() + 1;
            line->style.stroke = zr::Paint::solid(lineStyle.getColor("color", true).value_or(sColor));
            line->style.lineWidth = lineW;
            line->style.lineDash = lineDash;
        }
    }

    if (showEndLabel && !metas.empty() && !sName.empty()) {
        const auto& last = metas.back();
        auto* elbl = group->addNew<zr::Text>();
        elbl->text = sName + ": " + util::formatNumber(last.rawVal, 1);
        elbl->tx = last.pt.x + 6.0f;
        elbl->ty = last.pt.y;
        elbl->silent = true;
        elbl->z = seriesModel.z() + 3;
        elbl->ecData.isSeriesLabel = true;
        elbl->style.fontFamily = ctx.ecModel.fontFamily();
        elbl->style.fontSize = endLabelModel.getFloat("fontSize", 11.0f, true);
        elbl->style.textAlign = zr::TextAlign::Left;
        elbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        elbl->style.textFill = endLabelModel.getColor("color", true).value_or(sColor);
        elbl->style.hasTextFill = true;
    }

    // Symbols (interactive points)
    for (const auto& m : metas) {
        const auto& item = seriesModel.data().item(static_cast<std::size_t>(m.idx));
        const zr::Color col = item.visualColor.value_or(sColor);
        const float sz = item.visualSize.value_or(showSymbol ? symbolSize : 8.0f);
        const std::string sym = !item.visualSymbol.empty() ? item.visualSymbol : symbolType;

        if (auto el = util::createSymbol(showSymbol ? sym : "circle", m.pt.x, m.pt.y, sz, sz, col)) {
            if (!showSymbol) el->style.opacity = 0.01f; // Invisible hit target for click/hover
            el->z = seriesModel.z() + 2;
            el->ecData.hasDatum = true;
            el->ecData.seriesIndex = seriesModel.seriesIndex();
            el->ecData.dataIndex = m.idx;
            el->ecData.dataId = item.id;
            el->ecData.dataName = item.name;
            el->ecData.seriesName = sName;
            el->ecData.value = m.rawVal;
            applyDatumInteractionState(*el, ctx, item.id, sName, col);
            group->add(el);
        }
    }

    ctx.storage.addRoot(group);
    component::renderMarkers(ctx, seriesModel, cart);
}


} // namespace gChart::chart
