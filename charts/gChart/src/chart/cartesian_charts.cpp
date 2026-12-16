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

void renderScatter(const SeriesModel& seriesModel, RenderContext& ctx, bool isEffect) {
    const std::string cs = seriesModel.coordinateSystem();
    const auto cartOpt = (cs == "cartesian2d") ? ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex()) : std::nullopt;
    const auto* geo = cs == "geo" ? ctx.coordMgr.getGeo(seriesModel.geoIndex()) : nullptr;
    const auto* polar = cs == "polar" ? ctx.coordMgr.getPolar(seriesModel.polarIndex()) : nullptr;
    const auto* single = cs == "singleAxis" ? ctx.coordMgr.getSingleAxis(seriesModel.singleAxisIndex()) : nullptr;
    const auto* cal = cs == "calendar" ? ctx.coordMgr.getCalendar(seriesModel.calendarIndex()) : nullptr;
    const auto* mat = cs == "matrix" ? ctx.coordMgr.getMatrix(seriesModel.matrixIndex()) : nullptr;
    if (!cartOpt && !geo && !polar && !single && !cal && !mat) return;

    const zr::Color sColor = seriesModel.data().seriesColor;
    const std::string defaultSym = seriesModel.data().seriesSymbol;
    const float defaultSize = seriesModel.data().seriesSymbolSize;
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", false, true);
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-scatter-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut) continue;

        zr::Vec2 pt;
        double datumVal = 0.0;
        if (cal) {
            std::string dateStr = item.dimString(0);
            if (dateStr.empty() && item.rawItem.is_array() && !item.rawItem.empty() && item.rawItem[0].is_string()) {
                dateStr = item.rawItem[0].get<std::string>();
            }
            auto pOpt = cal->dataToPoint(dateStr);
            if (!pOpt) continue;
            pt = *pOpt;
            datumVal = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
        } else if (mat) {
            Option xKey, yKey;
            if (item.rawItem.is_array() && item.rawItem.size() >= 2) {
                xKey = item.rawItem[0];
                yKey = item.rawItem[1];
                datumVal = item.rawItem.size() >= 3 ? util::tryToNumber(item.rawItem[2]).value_or(0.0) : 0.0;
            } else if (item.rawItem.is_object() && item.rawItem.contains("value") &&
                       item.rawItem["value"].is_array() && item.rawItem["value"].size() >= 2) {
                xKey = item.rawItem["value"][0];
                yKey = item.rawItem["value"][1];
                datumVal = item.rawItem["value"].size() >= 3 ? util::tryToNumber(item.rawItem["value"][2]).value_or(0.0) : 0.0;
            } else {
                continue;
            }
            auto pOpt = mat->dataToPoint(xKey, yKey);
            if (!pOpt) continue;
            pt = *pOpt;
        } else if (single) {
            const double xVal = item.values.empty() ? static_cast<double>(i) : item.values[0];
            if (!std::isfinite(xVal)) continue;
            pt = single->dataToPoint(xVal);
            datumVal = item.values.size() >= 2 && std::isfinite(item.values[1]) ? item.values[1] : xVal;
        } else {
            if (item.values.size() < 2) continue;
            const double xVal = item.values[0];
            const double yVal = item.values[1];
            if (!std::isfinite(xVal) || !std::isfinite(yVal)) continue;
            if (geo) pt = geo->dataToPoint(xVal, yVal);
            else if (polar) pt = polar->dataToPoint(xVal, yVal);
            else pt = cartOpt->dataToPoint(xVal, yVal);
            datumVal = item.values.size() >= 3 && std::isfinite(item.values[2]) ? item.values[2] : yVal;
        }

        const zr::Color col = item.visualColor.value_or(sColor);
        float szW = item.visualSize.value_or(defaultSize);
        float szH = szW;
        if (const auto* szOpt = seriesModel.getRaw("symbolSize", true); szOpt && szOpt->is_array() && szOpt->size() >= 2) {
            szW = (*szOpt)[0].get<float>();
            szH = (*szOpt)[1].get<float>();
        }
        szW *= (0.25f + 0.75f * ctx.animProgress);
        szH *= (0.25f + 0.75f * ctx.animProgress);

        std::string sym = !item.visualSymbol.empty() ? item.visualSymbol : defaultSym;
        if (item.rawItem.is_object() && item.rawItem.contains("image") && item.rawItem["image"].is_string()) {
            sym = "image://" + item.rawItem["image"].get<std::string>();
        }

        if (isEffect) {
            auto* ripple = group->addNew<zr::Circle>();
            ripple->cx = pt.x; ripple->cy = pt.y;
            ripple->r = szW * 0.9f;
            ripple->silent = true;
            ripple->z = seriesModel.z();
            ripple->style.fill = zr::Paint::solid(util::withAlpha(col, 0.22f));
            ripple->style.stroke = zr::Paint::solid(util::withAlpha(col, 0.55f));
            ripple->style.lineWidth = 1.2f;
        }

        if (auto el = util::createSymbol(sym, pt.x, pt.y, szW, szH, col)) {
            el->z = seriesModel.z() + 1;
            el->ecData.hasDatum = true;
            el->ecData.seriesIndex = seriesModel.seriesIndex();
            el->ecData.dataIndex = static_cast<int>(i);
            el->ecData.dataId = item.id;
            el->ecData.dataName = item.name;
            el->ecData.seriesName = sName;
            el->ecData.value = datumVal;
            applyDatumInteractionState(*el, ctx, item.id, sName, col);
            group->add(el);
        }

        if (showLabel) {
            std::string txt;
            if (item.rawItem.is_object() && item.rawItem.contains("labelText") && item.rawItem["labelText"].is_string()) {
                txt = item.rawItem["labelText"].get<std::string>();
            } else if (!item.name.empty()) {
                txt = item.name;
            } else {
                txt = util::formatNumber(datumVal, 1);
            }
            if (!txt.empty()) {
                zr::Style ls;
                ls.fontFamily = ctx.ecModel.fontFamily();
                ls.fontSize = labelModel.getFloat("fontSize", 11.5f, true);
                ls.textAlign = zr::TextAlign::Center;
                ls.textVerticalAlign = zr::TextVerticalAlign::Bottom;
                ls.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
                ls.hasTextFill = true;
                util::emitRichOrPlainText(*group, txt, pt.x, pt.y - szH * 0.5f - 6.0f,
                                          ls, seriesModel.z() + 2, labelModel.getRaw("rich", true), true);
            }
        }
    }

    ctx.storage.addRoot(group);
    if (cartOpt) component::renderMarkers(ctx, seriesModel, *cartOpt);
}

void renderBoxplot(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const bool vertical = cart.isHorizontalBase();
    const zr::Color sColor = seriesModel.data().seriesColor;
    const float bandW = vertical ? cart.xAxis->getBandWidth() : cart.yAxis->getBandWidth();
    const float boxW = std::clamp(bandW * 0.42f, 12.0f, 44.0f);
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-boxplot-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut || item.values.size() < 5) continue;
        // Support [min, q1, median, q3, max] or [catIdx, min, q1, median, q3, max]
        const std::size_t off = item.values.size() >= 6 ? 1 : 0;
        const double catIdx = off == 1 ? item.values[0] : static_cast<double>(i);
        const double vMin = item.values[off + 0];
        const double vQ1  = item.values[off + 1];
        const double vMed = item.values[off + 2];
        const double vQ3  = item.values[off + 3];
        const double vMax = item.values[off + 4];
        if (!std::isfinite(vMin) || !std::isfinite(vMax)) continue;

        const zr::Color col = item.visualColor.value_or(sColor);
        if (vertical) {
            const float cx = cart.xAxis->dataToCoord(catIdx);
            const float yMin = cart.yAxis->dataToCoord(vMin);
            const float yQ1  = cart.yAxis->dataToCoord(vQ1);
            const float yMed = cart.yAxis->dataToCoord(vMed);
            const float yQ3  = cart.yAxis->dataToCoord(vQ3);
            const float yMax = cart.yAxis->dataToCoord(vMax);

            char buf[256];
            stun::graphics::format_svg_path(buf, sizeof(buf),
                "M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f",
                cx, yMax, cx, yQ3,
                cx, yQ1, cx, yMin,
                cx - boxW * 0.35f, yMax, cx + boxW * 0.35f, yMax,
                cx - boxW * 0.35f, yMin, cx + boxW * 0.35f, yMin);
            auto* whiskers = group->addNew<zr::Path>();
            whiskers->d = buf;
            whiskers->silent = true;
            whiskers->z = seriesModel.z();
            whiskers->style.stroke = zr::Paint::solid(col);
            whiskers->style.lineWidth = 1.6f;

            const float boxTop = (std::min)(yQ1, yQ3);
            const float boxH = (std::max)(2.0f, std::abs(yQ1 - yQ3));
            auto* box = group->addNew<zr::Rect>();
            box->rx = cx - boxW * 0.5f;
            box->ry = boxTop;
            box->width = boxW;
            box->height = boxH;
            box->setRadius(2.0f);
            box->z = seriesModel.z() + 1;
            box->style.fill = zr::Paint::solid(util::withAlpha(col, 0.25f));
            box->style.stroke = zr::Paint::solid(col);
            box->style.lineWidth = 1.8f;
            box->ecData.hasDatum = true;
            box->ecData.seriesIndex = seriesModel.seriesIndex();
            box->ecData.dataIndex = static_cast<int>(i);
            box->ecData.dataId = item.id;
            box->ecData.dataName = item.name;
            box->ecData.seriesName = sName;
            box->ecData.value = vMed;
            applyDatumInteractionState(*box, ctx, item.id, sName, col);

            auto* med = group->addNew<zr::Line>();
            med->x1 = cx - boxW * 0.5f; med->y1 = yMed;
            med->x2 = cx + boxW * 0.5f; med->y2 = yMed;
            med->silent = true; med->z = seriesModel.z() + 2;
            med->style.stroke = zr::Paint::solid(col);
            med->style.lineWidth = 2.4f;
        } else {
            // Horizontal boxplot (Y is category, X is value)
            const float cy = cart.yAxis->dataToCoord(catIdx);
            const float xMin = cart.xAxis->dataToCoord(vMin);
            const float xQ1  = cart.xAxis->dataToCoord(vQ1);
            const float xMed = cart.xAxis->dataToCoord(vMed);
            const float xQ3  = cart.xAxis->dataToCoord(vQ3);
            const float xMax = cart.xAxis->dataToCoord(vMax);

            char buf[256];
            stun::graphics::format_svg_path(buf, sizeof(buf),
                "M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f",
                xMin, cy, xQ1, cy,
                xQ3, cy, xMax, cy,
                xMin, cy - boxW * 0.35f, xMin, cy + boxW * 0.35f,
                xMax, cy - boxW * 0.35f, xMax, cy + boxW * 0.35f);
            auto* whiskers = group->addNew<zr::Path>();
            whiskers->d = buf;
            whiskers->silent = true;
            whiskers->z = seriesModel.z();
            whiskers->style.stroke = zr::Paint::solid(col);
            whiskers->style.lineWidth = 1.6f;

            const float boxLeft = (std::min)(xQ1, xQ3);
            const float boxLen = (std::max)(2.0f, std::abs(xQ3 - xQ1));
            auto* box = group->addNew<zr::Rect>();
            box->rx = boxLeft;
            box->ry = cy - boxW * 0.5f;
            box->width = boxLen;
            box->height = boxW;
            box->setRadius(2.0f);
            box->z = seriesModel.z() + 1;
            box->style.fill = zr::Paint::solid(util::withAlpha(col, 0.25f));
            box->style.stroke = zr::Paint::solid(col);
            box->style.lineWidth = 1.8f;
            box->ecData.hasDatum = true;
            box->ecData.seriesIndex = seriesModel.seriesIndex();
            box->ecData.dataIndex = static_cast<int>(i);
            box->ecData.dataId = item.id;
            box->ecData.dataName = item.name;
            box->ecData.seriesName = sName;
            box->ecData.value = vMed;
            applyDatumInteractionState(*box, ctx, item.id, sName, col);

            auto* med = group->addNew<zr::Line>();
            med->x1 = xMed; med->y1 = cy - boxW * 0.5f;
            med->x2 = xMed; med->y2 = cy + boxW * 0.5f;
            med->silent = true; med->z = seriesModel.z() + 2;
            med->style.stroke = zr::Paint::solid(col);
            med->style.lineWidth = 2.4f;
        }
    }

    ctx.storage.addRoot(group);
    component::renderMarkers(ctx, seriesModel, cart);
}

void renderCandlestick(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const auto is = seriesModel.getModel("itemStyle");
    // ECharts 6 default candlestick bullish/bearish/doji colors & border width
    const zr::Color upColor = is.getColor("color", true).value_or(util::parseColor("#eb5454").value());
    const zr::Color downColor = is.getColor("color0", true).value_or(util::parseColor("#47b262").value());
    const zr::Color upBorder = is.getColor("borderColor", true).value_or(upColor);
    const zr::Color downBorder = is.getColor("borderColor0", true).value_or(downColor);
    const zr::Color dojiBorder = is.getColor("borderColorDoji", true).value_or(upBorder);
    const float borderW = is.getFloat("borderWidth", 1.2f, true);
    const bool isOhlcBar = (seriesModel.subType() == "ohlc") ||
                           (seriesModel.getString("style", "", true) == "ohlc");
    const bool hollowBull = seriesModel.getBool("hollow", false, true) || upColor.a < 0.05f;
    const bool horizontal = (seriesModel.getString("layout", "", true) == "horizontal") ||
                            (cart.yAxis->type() == AxisType::Category || cart.yAxis->type() == AxisType::Time);

    const Axis& coordAx = horizontal ? *cart.yAxis : *cart.xAxis;
    const Axis& valAx = horizontal ? *cart.xAxis : *cart.yAxis;

    const float bandW = coordAx.type() == AxisType::Category
        ? coordAx.getBandWidth()
        : ((horizontal ? cart.rect.height : cart.rect.width) /
           static_cast<float>((std::max)(std::size_t{4}, seriesModel.data().count())));
    float bodyW = std::clamp(bandW * 0.58f, 1.0f, 32.0f);
    if (const auto* bwOpt = seriesModel.getRaw("barWidth", true)) {
        bodyW = static_cast<float>(util::parsePercent(*bwOpt, bandW, bodyW));
    }
    if (const auto* bMax = seriesModel.getRaw("barMaxWidth", true)) {
        bodyW = (std::min)(bodyW, static_cast<float>(util::parsePercent(*bMax, bandW, bodyW)));
    }
    if (const auto* bMin = seriesModel.getRaw("barMinWidth", true)) {
        bodyW = (std::max)(bodyW, static_cast<float>(util::parsePercent(*bMin, bandW, bodyW)));
    }
    const bool largeMode = seriesModel.getBool("large", false, true) &&
                           static_cast<int>(seriesModel.data().count()) >= seriesModel.getInt("largeThreshold", 600, true);
    const bool isSimpleBox = largeMode || (bodyW <= 1.6f);
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-candlestick-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();
    group->clipRect = cart.rect;

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut || item.values.size() < 4) continue;
        // Support both 4-tuple [open, close, lowest, highest] and 5-tuple [xOrDate, open, close, lowest, highest]
        const std::size_t off = (item.values.size() >= 5) ? 1 : 0;
        const double open  = item.values[off + 0];
        const double close = item.values[off + 1];
        const double low   = item.values[off + 2];
        const double high  = item.values[off + 3];
        if (!std::isfinite(open) || !std::isfinite(close)) continue;

        double coordVal = static_cast<double>(i);
        if (off == 1) {
            if (coordAx.type() == AxisType::Time && !item.strValues.empty()) {
                if (auto ed = CalendarCoord::parseDateToEpochDay(item.strValues[0])) {
                    coordVal = static_cast<double>(*ed) * 86400000.0;
                } else if (std::isfinite(item.values[0])) {
                    coordVal = item.values[0];
                }
            } else if (coordAx.type() == AxisType::Category) {
                const double scaleMax = (coordAx.scale() && std::isfinite(coordAx.scale()->max()))
                    ? coordAx.scale()->max() : 0.0;
                const double maxCat = (std::max)(static_cast<double>(seriesModel.data().count()), scaleMax) + 1.0;
                if (std::isfinite(item.values[0]) && item.values[0] >= -0.5 && item.values[0] <= maxCat) {
                    coordVal = item.values[0];
                }
            } else if (std::isfinite(item.values[0])) {
                coordVal = item.values[0];
            }
        }

        const bool isDoji = std::abs(close - open) < 1e-9;
        const bool isBull = close >= open;
        const zr::Color fill = isBull ? upColor : downColor;
        const zr::Color border = isDoji ? dojiBorder : (isBull ? upBorder : downBorder);

        const float cPos = coordAx.dataToCoord(coordVal);
        const float vOpen = valAx.dataToCoord(open);
        const float vClose = valAx.dataToCoord(close);
        const float vLow = valAx.dataToCoord(low);
        const float vHigh = valAx.dataToCoord(high);

        // Skip bars entirely outside visible zoomed grid
        if (!horizontal && (cPos + bodyW < cart.rect.x || cPos - bodyW > cart.rect.right())) continue;
        if (horizontal && (cPos + bodyW < cart.rect.y || cPos - bodyW > cart.rect.bottom())) continue;

        if (isOhlcBar) {
            // Western OHLC tick bar: vertical high-low stem + open tick (left) + close tick (right)
            const float tickHalf = (std::max)(3.5f, bodyW * 0.5f);
            const float sw = (std::max)(1.6f, borderW);
            auto* stem = group->addNew<zr::Line>();
            if (!horizontal) {
                stem->x1 = cPos; stem->y1 = vHigh; stem->x2 = cPos; stem->y2 = vLow;
            } else {
                stem->x1 = vLow; stem->y1 = cPos; stem->x2 = vHigh; stem->y2 = cPos;
            }
            stem->silent = true;
            stem->z = seriesModel.z() + 1;
            stem->style.stroke = zr::Paint::solid(border);
            stem->style.lineWidth = sw;

            auto* tOpen = group->addNew<zr::Line>();
            auto* tClose = group->addNew<zr::Line>();
            if (!horizontal) {
                tOpen->x1 = cPos - tickHalf; tOpen->y1 = vOpen; tOpen->x2 = cPos; tOpen->y2 = vOpen;
                tClose->x1 = cPos; tClose->y1 = vClose; tClose->x2 = cPos + tickHalf; tClose->y2 = vClose;
            } else {
                tOpen->x1 = vOpen; tOpen->y1 = cPos - tickHalf; tOpen->x2 = vOpen; tOpen->y2 = cPos;
                tClose->x1 = vClose; tClose->y1 = cPos; tClose->x2 = vClose; tClose->y2 = cPos + tickHalf;
            }
            tOpen->silent = true; tOpen->z = seriesModel.z() + 1;
            tOpen->style.stroke = zr::Paint::solid(border); tOpen->style.lineWidth = sw;
            tClose->silent = true; tClose->z = seriesModel.z() + 1;
            tClose->style.stroke = zr::Paint::solid(border); tClose->style.lineWidth = sw;

            // Invisible full-bar hit target for comfortable OHLC hover & click selection
            auto* hitBox = group->addNew<zr::Rect>();
            if (!horizontal) {
                hitBox->rx = cPos - tickHalf;
                hitBox->ry = (std::min)(vHigh, vLow);
                hitBox->width = tickHalf * 2.0f;
                hitBox->height = (std::max)(6.0f, std::abs(vLow - vHigh));
            } else {
                hitBox->rx = (std::min)(vLow, vHigh);
                hitBox->ry = cPos - tickHalf;
                hitBox->width = (std::max)(6.0f, std::abs(vHigh - vLow));
                hitBox->height = tickHalf * 2.0f;
            }
            hitBox->z = seriesModel.z() + 2;
            hitBox->style.fill = zr::Paint::solid(zr::Color(border.r, border.g, border.b, 0.004f));
            hitBox->ecData.hasDatum = true;
            hitBox->ecData.seriesIndex = seriesModel.seriesIndex();
            hitBox->ecData.dataIndex = static_cast<int>(i);
            hitBox->ecData.dataId = item.id;
            hitBox->ecData.dataName = item.name;
            hitBox->ecData.seriesName = sName;
            hitBox->ecData.value = close;
            applyDatumInteractionState(*hitBox, ctx, item.id, sName, border);
            zr::StyleOverride ohlcEmph;
            ohlcEmph.fill = zr::Paint::solid(util::withAlpha(border, 0.16f));
            ohlcEmph.stroke = zr::Paint::solid(border);
            ohlcEmph.lineWidth = 1.6f;
            hitBox->setState("emphasis", ohlcEmph);
            continue;
        }

        if (isSimpleBox) {
            // High-density thin OHLC bar (mirrors ECharts CandlestickView large/isSimpleBox mode)
            auto* wick = group->addNew<zr::Line>();
            if (!horizontal) {
                wick->x1 = cPos; wick->y1 = vHigh; wick->x2 = cPos; wick->y2 = vLow;
            } else {
                wick->x1 = vLow; wick->y1 = cPos; wick->x2 = vHigh; wick->y2 = cPos;
            }
            wick->z = seriesModel.z() + 1;
            wick->style.stroke = zr::Paint::solid(border);
            wick->style.lineWidth = 1.2f;
            wick->ecData.hasDatum = true;
            wick->ecData.seriesIndex = seriesModel.seriesIndex();
            wick->ecData.dataIndex = static_cast<int>(i);
            wick->ecData.dataId = item.id;
            wick->ecData.dataName = item.name;
            wick->ecData.seriesName = sName;
            wick->ecData.value = close;
            applyDatumInteractionState(*wick, ctx, item.id, sName, border);
            continue;
        }

        const float bMin = (std::min)(vOpen, vClose);
        const float bMax = (std::max)(vOpen, vClose);
        const float bLen = (std::max)(2.0f, bMax - bMin);
        const bool drawHollow = isBull && hollowBull;

        if (!horizontal) {
            if (drawHollow) {
                // Split upper & lower wicks around hollow candle body
                auto* wHi = group->addNew<zr::Line>();
                wHi->x1 = cPos; wHi->y1 = vHigh; wHi->x2 = cPos; wHi->y2 = bMin;
                wHi->silent = true; wHi->z = seriesModel.z();
                wHi->style.stroke = zr::Paint::solid(border); wHi->style.lineWidth = (std::max)(1.0f, borderW);
                auto* wLo = group->addNew<zr::Line>();
                wLo->x1 = cPos; wLo->y1 = bMax; wLo->x2 = cPos; wLo->y2 = vLow;
                wLo->silent = true; wLo->z = seriesModel.z();
                wLo->style.stroke = zr::Paint::solid(border); wLo->style.lineWidth = (std::max)(1.0f, borderW);
            } else {
                auto* wick = group->addNew<zr::Line>();
                wick->x1 = cPos; wick->y1 = vHigh;
                wick->x2 = cPos; wick->y2 = vLow;
                wick->silent = true; wick->z = seriesModel.z();
                wick->style.stroke = zr::Paint::solid(border);
                wick->style.lineWidth = (std::max)(1.0f, borderW);
            }

            auto* body = group->addNew<zr::Rect>();
            body->rx = cPos - bodyW * 0.5f;
            body->ry = bMin;
            body->width = bodyW;
            body->height = bLen;
            body->z = seriesModel.z() + 1;
            body->style.fill = drawHollow ? zr::Paint::none() : zr::Paint::solid(fill);
            body->style.stroke = zr::Paint::solid(border);
            body->style.lineWidth = borderW;
            body->ecData.hasDatum = true;
            body->ecData.seriesIndex = seriesModel.seriesIndex();
            body->ecData.dataIndex = static_cast<int>(i);
            body->ecData.dataId = item.id;
            body->ecData.dataName = item.name;
            body->ecData.seriesName = sName;
            body->ecData.value = close;
            applyDatumInteractionState(*body, ctx, item.id, sName, drawHollow ? border : fill);
        } else {
            // Horizontal candlestick
            auto* wick = group->addNew<zr::Line>();
            wick->x1 = vLow; wick->y1 = cPos;
            wick->x2 = vHigh; wick->y2 = cPos;
            wick->silent = true; wick->z = seriesModel.z();
            wick->style.stroke = zr::Paint::solid(border);
            wick->style.lineWidth = (std::max)(1.0f, borderW);

            auto* body = group->addNew<zr::Rect>();
            body->rx = bMin;
            body->ry = cPos - bodyW * 0.5f;
            body->width = bLen;
            body->height = bodyW;
            body->z = seriesModel.z() + 1;
            body->style.fill = drawHollow ? zr::Paint::none() : zr::Paint::solid(fill);
            body->style.stroke = zr::Paint::solid(border);
            body->style.lineWidth = borderW;
            body->ecData.hasDatum = true;
            body->ecData.seriesIndex = seriesModel.seriesIndex();
            body->ecData.dataIndex = static_cast<int>(i);
            body->ecData.dataId = item.id;
            body->ecData.dataName = item.name;
            body->ecData.seriesName = sName;
            body->ecData.value = close;
            applyDatumInteractionState(*body, ctx, item.id, sName, drawHollow ? border : fill);
        }
    }
    ctx.storage.addRoot(group);
    component::renderMarkers(ctx, seriesModel, cart);
}

void renderHeatmap(const SeriesModel& seriesModel, RenderContext& ctx) {
    const std::string cs = seriesModel.coordinateSystem();
    const auto* cal = cs == "calendar" ? ctx.coordMgr.getCalendar(seriesModel.calendarIndex()) : nullptr;
    const auto* mat = cs == "matrix" ? ctx.coordMgr.getMatrix(seriesModel.matrixIndex()) : nullptr;
    const auto cartOpt = (cs == "cartesian2d") ? ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex()) : std::nullopt;
    if (!cal && !mat && !cartOpt) return;

    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", false, true);
    const std::string lblFmt = labelModel.getString("formatter", "", true);
    const auto isModel = seriesModel.getModel("itemStyle");
    const float cellBorderW = isModel.getFloat("borderWidth", 0.0f, true);
    const auto cellBorderCol = isModel.getColor("borderColor", true);
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};
    const bool hasVisualMap = !ctx.ecModel.getComponents("visualMap").empty();

    // Auto extent for fallback heat coloring when no visualMap is configured
    Extent valExt;
    for (const auto& it : seriesModel.data().items()) {
        if (cal && it.values.size() >= 2) valExt.include(it.values[1]);
        else if (it.values.size() >= 3) valExt.include(it.values[2]);
    }

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-heatmap-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut) continue;

        zr::BoundingRect cellRect;
        double val = 0.0;
        std::string datumName = item.name;

        if (cal) {
            std::string dateStr = item.dimString(0);
            if (dateStr.empty() && item.rawItem.is_array() && !item.rawItem.empty() && item.rawItem[0].is_string()) {
                dateStr = item.rawItem[0].get<std::string>();
            }
            auto rOpt = cal->dateToCell(dateStr);
            if (!rOpt) continue;
            cellRect = *rOpt;
            val = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
            if (datumName.empty()) datumName = dateStr;
        } else if (mat) {
            Option xKey, yKey;
            if (item.rawItem.is_array() && item.rawItem.size() >= 3) {
                xKey = item.rawItem[0];
                yKey = item.rawItem[1];
                val = util::tryToNumber(item.rawItem[2]).value_or(0.0);
            } else if (item.rawItem.is_object() && item.rawItem.contains("value") &&
                       item.rawItem["value"].is_array() && item.rawItem["value"].size() >= 3) {
                xKey = item.rawItem["value"][0];
                yKey = item.rawItem["value"][1];
                val = util::tryToNumber(item.rawItem["value"][2]).value_or(0.0);
            } else {
                continue;
            }
            auto rOpt = mat->getCellRect(xKey, yKey);
            if (!rOpt) continue;
            cellRect = *rOpt;
        } else {
            if (item.values.size() < 3) continue;
            const double xi = item.values[0];
            const double yi = item.values[1];
            val = item.values[2];
            if (!std::isfinite(xi) || !std::isfinite(yi) || !std::isfinite(val)) continue;
            const float cellW = cartOpt->xAxis->getBandWidth();
            const float cellH = cartOpt->yAxis->getBandWidth();
            const float cx = cartOpt->xAxis->dataToCoord(xi);
            const float cy = cartOpt->yAxis->dataToCoord(yi);
            cellRect = {cx - cellW * 0.5f, cy - cellH * 0.5f, cellW, cellH};
        }

        zr::Color col = item.visualColor.value_or(seriesModel.data().seriesColor);
        if (!hasVisualMap && valExt.valid() && valExt.span() > 1e-9) {
            const float t = static_cast<float>((val - valExt.min) / valExt.span());
            col = util::lerpColor(util::parseColor("#e0f2fe").value(),
                                  ctx.ecModel.getPaletteColor(0), t);
        }

        auto* cell = group->addNew<zr::Rect>();
        cell->rx = cellRect.x + 1.0f;
        cell->ry = cellRect.y + 1.0f;
        cell->width = (std::max)(2.0f, cellRect.width - 2.0f);
        cell->height = (std::max)(2.0f, cellRect.height - 2.0f);
        if (isModel.has("borderRadius", true)) {
            cell->r = util::parseBorderRadius(*isModel.getRaw("borderRadius", true), 2.0f);
        } else {
            cell->setRadius(2.0f);
        }
        cell->z = seriesModel.z();
        cell->style.fill = zr::Paint::solid(col);
        if (cellBorderW > 0.0f) {
            cell->style.stroke = zr::Paint::solid(cellBorderCol.value_or(zr::Color::White));
            cell->style.lineWidth = cellBorderW;
        }
        cell->ecData.hasDatum = true;
        cell->ecData.seriesIndex = seriesModel.seriesIndex();
        cell->ecData.dataIndex = static_cast<int>(i);
        cell->ecData.dataId = item.id;
        cell->ecData.dataName = datumName;
        cell->ecData.seriesName = sName;
        cell->ecData.value = val;
        applyDatumInteractionState(*cell, ctx, item.id, sName, col);

        if (showLabel) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = lblFmt.empty()
                ? util::formatNumber(val, 1)
                : util::formatTemplate(lblFmt, sName, datumName, util::formatNumber(val, 1));
            lbl->tx = cellRect.cx(); lbl->ty = cellRect.cy();
            lbl->silent = true; lbl->z = seriesModel.z() + 1;
            lbl->ecData.isSeriesLabel = true;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = labelModel.getFloat("fontSize", 11.0f, true);
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
            lbl->style.hasTextFill = true;
        }
    }
    ctx.storage.addRoot(group);
}

void renderCustom(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto cartOpt = ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex());
    if (!cartOpt) return;
    const auto& cart = *cartOpt;

    const std::string shapeKind = seriesModel.getString("renderShape", "errorbar", true);
    const zr::Color sColor = seriesModel.data().seriesColor;
    const std::string sName = seriesModel.has("name", true) ? seriesModel.name() : std::string{};

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-custom-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    if (shapeKind == "errorbar") {
        // Data format: [x, value, low, high] or [x, low, high]
        const float capHalf = 6.0f;
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut || item.values.size() < 3) continue;
            const double xv = item.values[0];
            const double val = item.values.size() >= 4 ? item.values[1] : (item.values[1] + item.values[2]) * 0.5;
            const double lo = item.values.size() >= 4 ? item.values[2] : item.values[1];
            const double hi = item.values.size() >= 4 ? item.values[3] : item.values[2];
            const float px = cart.xAxis->dataToCoord(xv);
            const float yTop = cart.yAxis->dataToCoord(hi);
            const float yBot = cart.yAxis->dataToCoord(lo);
            const float yMid = cart.yAxis->dataToCoord(val);
            const zr::Color col = item.visualColor.value_or(sColor);

            char buf[256];
            stun::graphics::format_svg_path(buf, sizeof(buf),
                "M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f M %.3f %.3f L %.3f %.3f",
                px, yTop, px, yBot,
                px - capHalf, yTop, px + capHalf, yTop,
                px - capHalf, yBot, px + capHalf, yBot);
            auto* bar = group->addNew<zr::Path>();
            bar->d = buf;
            bar->bounds = {px - capHalf - 2.0f, (std::min)(yTop, yBot) - 2.0f,
                           capHalf * 2.0f + 4.0f, std::abs(yBot - yTop) + 4.0f};
            bar->z = seriesModel.z();
            bar->style.stroke = zr::Paint::solid(col);
            bar->style.lineWidth = 2.0f;
            bar->ecData.hasDatum = true;
            bar->ecData.seriesIndex = seriesModel.seriesIndex();
            bar->ecData.dataIndex = static_cast<int>(i);
            bar->ecData.dataId = item.id;
            bar->ecData.dataName = item.name;
            bar->ecData.seriesName = sName;
            bar->ecData.value = val;
            applyDatumInteractionState(*bar, ctx, item.id, sName, col);

            auto* dot = group->addNew<zr::Circle>();
            dot->cx = px; dot->cy = yMid; dot->r = 4.0f;
            dot->z = seriesModel.z() + 1;
            dot->style.fill = zr::Paint::solid(col);
            dot->ecData = bar->ecData;
        }
    } else if (shapeKind == "errorband") {
        // Data format: [x, value, low, high]
        std::vector<zr::Vec2> upperPts, lowerPts, midPts;
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut || item.values.size() < 4) continue;
            const float px = cart.xAxis->dataToCoord(item.values[0]);
            const float yMid = cart.yAxis->dataToCoord(item.values[1]);
            const float yLo = cart.yAxis->dataToCoord(item.values[2]);
            const float yHi = cart.yAxis->dataToCoord(item.values[3]);
            upperPts.push_back({px, yHi});
            lowerPts.push_back({px, yLo});
            midPts.push_back({px, yMid});

            auto* dot = group->addNew<zr::Circle>();
            dot->cx = px; dot->cy = yMid; dot->r = 4.5f;
            dot->z = seriesModel.z() + 2;
            dot->style.fill = zr::Paint::solid(sColor);
            dot->ecData.hasDatum = true;
            dot->ecData.seriesIndex = seriesModel.seriesIndex();
            dot->ecData.dataIndex = static_cast<int>(i);
            dot->ecData.dataId = item.id;
            dot->ecData.dataName = item.name;
            dot->ecData.seriesName = sName;
            dot->ecData.value = item.values[1];
            applyDatumInteractionState(*dot, ctx, item.id, sName, sColor);
        }
        if (upperPts.size() >= 2) {
            auto* band = group->addNew<zr::Polygon>();
            band->points = upperPts;
            for (auto it = lowerPts.rbegin(); it != lowerPts.rend(); ++it) band->points.push_back(*it);
            band->silent = true; band->z = seriesModel.z();
            band->style.fill = zr::Paint::solid(util::withAlpha(sColor, 0.24f));

            auto* midLine = group->addNew<zr::Polyline>();
            midLine->points = midPts;
            midLine->silent = true; midLine->z = seriesModel.z() + 1;
            midLine->style.stroke = zr::Paint::solid(sColor);
            midLine->style.lineWidth = 2.0f;
        }
    } else if (shapeKind == "trail") {
        // Variable-width trail: [x, y, size]
        std::vector<zr::Vec2> pts;
        std::vector<float> sizes;
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut || item.values.size() < 2) continue;
            const float px = cart.xAxis->dataToCoord(item.values[0]);
            const float py = cart.yAxis->dataToCoord(item.values[1]);
            const float sz = item.values.size() >= 3 ? static_cast<float>(item.values[2]) : 4.0f;
            pts.push_back({px, py});
            sizes.push_back(std::clamp(sz * 0.7f, 2.0f, 16.0f));
        }
        for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
            const float dx = pts[i + 1].x - pts[i].x;
            const float dy = pts[i + 1].y - pts[i].y;
            const float len = (std::max)(1e-4f, std::hypot(dx, dy));
            const float nx = -dy / len;
            const float ny = dx / len;
            const float w0 = sizes[i] * 0.5f;
            const float w1 = sizes[i + 1] * 0.5f;
            auto* seg = group->addNew<zr::Polygon>();
            seg->points = {
                {pts[i].x + nx * w0, pts[i].y + ny * w0},
                {pts[i + 1].x + nx * w1, pts[i + 1].y + ny * w1},
                {pts[i + 1].x - nx * w1, pts[i + 1].y - ny * w1},
                {pts[i].x - nx * w0, pts[i].y - ny * w0}
            };
            seg->z = seriesModel.z();
            seg->style.fill = zr::Paint::solid(sColor);
            const auto& item = seriesModel.data().item(i);
            seg->ecData.hasDatum = true;
            seg->ecData.seriesIndex = seriesModel.seriesIndex();
            seg->ecData.dataIndex = static_cast<int>(i);
            seg->ecData.dataId = item.id;
            seg->ecData.dataName = item.name;
            seg->ecData.seriesName = sName;
            seg->ecData.value = item.values[1];
            applyDatumInteractionState(*seg, ctx, item.id, sName, sColor);
        }
    } else if (shapeKind == "tick") {
        // Horizontal tick marks at (x, y)
        const float halfW = std::clamp(cart.xAxis->getBandWidth() * 0.3f, 8.0f, 24.0f);
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut || item.values.size() < 2) continue;
            const float px = cart.xAxis->dataToCoord(item.values[0]);
            const float py = cart.yAxis->dataToCoord(item.values[1]);
            const zr::Color col = item.visualColor.value_or(sColor);
            auto* r = group->addNew<zr::Rect>();
            r->rx = px - halfW; r->ry = py - 2.0f;
            r->width = halfW * 2.0f; r->height = 4.0f;
            r->setRadius(2.0f); r->z = seriesModel.z();
            r->style.fill = zr::Paint::solid(col);
            r->ecData.hasDatum = true;
            r->ecData.seriesIndex = seriesModel.seriesIndex();
            r->ecData.dataIndex = static_cast<int>(i);
            r->ecData.dataId = item.id;
            r->ecData.dataName = item.name;
            r->ecData.seriesName = sName;
            r->ecData.value = item.values[1];
            applyDatumInteractionState(*r, ctx, item.id, sName, col);
        }
    } else if (shapeKind == "rule") {
        // Horizontal reference rules spanning the plot width
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& item = seriesModel.data().item(i);
            if (item.filteredOut || item.values.empty()) continue;
            const double yv = item.values.size() >= 2 ? item.values[1] : item.values[0];
            const float py = cart.yAxis->dataToCoord(yv);
            const zr::Color col = item.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
            auto* ln = group->addNew<zr::Line>();
            ln->x1 = cart.rect.x; ln->y1 = py;
            ln->x2 = cart.rect.right(); ln->y2 = py;
            ln->z = seriesModel.z();
            ln->style.stroke = zr::Paint::solid(col);
            ln->style.lineWidth = 2.5f;
            ln->ecData.hasDatum = true;
            ln->ecData.seriesIndex = seriesModel.seriesIndex();
            ln->ecData.dataIndex = static_cast<int>(i);
            ln->ecData.dataId = item.id;
            ln->ecData.dataName = item.name;
            ln->ecData.seriesName = !item.name.empty() ? item.name : sName;
            ln->ecData.value = yv;
            applyDatumInteractionState(*ln, ctx, item.id, ln->ecData.seriesName, col);
        }
    }

    ctx.storage.addRoot(group);
}

} // namespace gChart::chart
