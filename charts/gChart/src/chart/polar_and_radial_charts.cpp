#include "gChart/chart/charts.h"
#include "gChart/data/tree.h"
#include "gChart/layout/layouts.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/number.h"
#include "gChart/util/symbol.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cmath>

namespace gChart::chart {

namespace {
constexpr float kPi = 3.14159265358979323846f;
} // namespace

void renderPie(const SeriesModel& seriesModel, RenderContext& ctx) {
    const bool hasTitle = ctx.showTitle && !ctx.ecModel.getComponents("title").empty();
    const bool hasLegend = ctx.showLegend && !ctx.legendItems.empty();
    auto slices = layout::computePieLayout(seriesModel, ctx.width, ctx.height, hasTitle, hasLegend);
    if (slices.empty()) return;

    // Support placing mini Pie charts inside Calendar or Matrix cells (ECharts 6.1.0 feature!)
    const std::string cs = seriesModel.coordinateSystem();
    if (cs == "calendar" || cs == "matrix") {
        std::optional<zr::BoundingRect> cell;
        const Option* coordOpt = seriesModel.getRaw("center", true);
        if (!coordOpt) coordOpt = seriesModel.getRaw("coord", true);
        if (cs == "calendar") {
            if (const auto* cal = ctx.coordMgr.getCalendar(seriesModel.calendarIndex())) {
                if (coordOpt && coordOpt->is_string()) {
                    cell = cal->dateToCell(coordOpt->get<std::string>());
                }
            }
        } else if (cs == "matrix") {
            if (const auto* mat = ctx.coordMgr.getMatrix(seriesModel.matrixIndex())) {
                if (coordOpt && coordOpt->is_array() && coordOpt->size() >= 2) {
                    cell = mat->getCellRect((*coordOpt)[0], (*coordOpt)[1]);
                }
            }
        }
        if (cell) {
            const float maxR = (std::min)(cell->width, cell->height) * 0.42f;
            const float scaleR = slices.front().r > 1e-4f ? (std::min)(1.0f, maxR / slices.front().r) : 1.0f;
            for (auto& sl : slices) {
                sl.cx = cell->cx();
                sl.cy = cell->cy();
                sl.r *= scaleR;
                sl.r0 *= scaleR;
            }
        }
    }

    const bool clockwise = seriesModel.getBool("clockwise", true, true);
    const bool avoidLabelOverlap = seriesModel.getBool("avoidLabelOverlap", true, true);
    const float selectedOffset = seriesModel.getFloat("selectedOffset", 10.0f, true);
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", true, true);
    const std::string labelFmt = labelModel.getString("formatter", "", true);
    const float labelFontSize = labelModel.getFloat("fontSize", 11.5f, true);
    const auto labelLineModel = seriesModel.getModel("labelLine");
    const bool showLabelLine = labelLineModel.getBool("show", showLabel, true);
    const auto isModel = seriesModel.getModel("itemStyle");
    const zr::Color borderCol = isModel.getColor("borderColor", true).value_or(zr::Color::White);
    const float borderW = isModel.getFloat("borderWidth", 0.0f, true);
    const float cornerRad = isModel.getFloat("borderRadius", 0.0f, true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-pie-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    const float originStart = slices.front().startAngle;

    struct PieLabelCandidate {
        bool rightSide = true;
        float p1x = 0.0f, p1y = 0.0f;
        float p2x = 0.0f, y = 0.0f;
        float p3x = 0.0f;
        zr::Color col;
        std::string text;
    };
    std::vector<PieLabelCandidate> leftLabels;
    std::vector<PieLabelCandidate> rightLabels;

    for (const auto& sl : slices) {
        const auto& item = seriesModel.data().item(static_cast<std::size_t>(sl.dataIndex));
        const zr::Color col = item.visualColor.value_or(ctx.ecModel.getPaletteColor(static_cast<std::size_t>(sl.dataIndex)));
        const float a0 = originStart + (sl.startAngle - originStart) * ctx.animProgress;
        const float a1 = originStart + (sl.endAngle - originStart) * ctx.animProgress;

        const bool isExploded = ctx.ecModel.isPieSliceSelected(seriesModel.seriesIndex(), item.id);
        const float cosM = std::cos(sl.midAngle);
        const float sinM = std::sin(sl.midAngle);
        const float scx = sl.cx + (isExploded ? cosM * selectedOffset : 0.0f);
        const float scy = sl.cy + (isExploded ? sinM * selectedOffset : 0.0f);

        auto* sec = group->addNew<zr::Sector>();
        sec->cx = scx; sec->cy = scy;
        sec->r0 = sl.r0; sec->r = sl.r;
        sec->startAngle = a0; sec->endAngle = a1;
        sec->clockwise = clockwise;
        sec->cornerRadius = cornerRad;
        sec->z = seriesModel.z();
        sec->style.fill = zr::Paint::solid(col);
        if (borderW > 0.0f) {
            sec->style.stroke = zr::Paint::solid(borderCol);
            sec->style.lineWidth = borderW;
        }
        sec->ecData.hasDatum = true;
        sec->ecData.isPieSlice = true;
        sec->ecData.seriesIndex = seriesModel.seriesIndex();
        sec->ecData.dataIndex = sl.dataIndex;
        sec->ecData.dataId = item.id;
        sec->ecData.dataName = item.name;
        sec->ecData.seriesName = item.name;
        sec->ecData.value = item.primaryValue();
        applyDatumInteractionState(*sec, ctx, item.id, item.name, col);

        if (showLabel && !item.name.empty() && ctx.animProgress > 0.6f) {
            const bool rightSide = cosM >= 0.0f;
            const float p1x = scx + (sl.r + 4.0f) * cosM;
            const float p1y = scy + (sl.r + 4.0f) * sinM;
            const float p2x = scx + (sl.r + 16.0f) * cosM;
            const float p2y = scy + (sl.r + 16.0f) * sinM;
            const float p3x = p2x + (rightSide ? 12.0f : -12.0f);

            std::string lblText = item.name;
            if (!labelFmt.empty()) {
                lblText = util::formatTemplate(labelFmt, seriesModel.name(), item.name,
                                               util::formatNumber(item.primaryValue(), 1),
                                               util::formatNumber(sl.percent, 1));
            }
            PieLabelCandidate cand{rightSide, p1x, p1y, p2x, p2y, p3x, col, std::move(lblText)};
            if (rightSide) rightLabels.push_back(std::move(cand));
            else leftLabels.push_back(std::move(cand));
        }
    }

    auto relaxSideLabels = [&](std::vector<PieLabelCandidate>& list) {
        if (list.empty()) return;
        const float minGap = labelFontSize + 5.0f;
        const float topBound = 12.0f;
        const float bottomBound = (std::max)(topBound + minGap, ctx.height - 12.0f);
        if (avoidLabelOverlap && list.size() > 1) {
            std::sort(list.begin(), list.end(),
                      [](const PieLabelCandidate& a, const PieLabelCandidate& b) { return a.y < b.y; });
            // Forward pass: push overlapping labels downward
            list[0].y = (std::max)(topBound, list[0].y);
            for (std::size_t i = 1; i < list.size(); ++i) {
                if (list[i].y < list[i - 1].y + minGap) {
                    list[i].y = list[i - 1].y + minGap;
                }
            }
            // Backward pass: pull back inside bottom viewport bound
            if (list.back().y > bottomBound) {
                list.back().y = bottomBound;
                for (std::size_t i = list.size() - 1; i > 0; --i) {
                    if (list[i - 1].y > list[i].y - minGap) {
                        list[i - 1].y = list[i].y - minGap;
                    }
                }
                if (list[0].y < topBound) list[0].y = topBound;
            }
        }

        const zr::Color textCol = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
        const Option* richOpt = labelModel.getRaw("rich", true);
        for (const auto& c : list) {
            if (showLabelLine) {
                auto* ll = group->addNew<zr::Polyline>();
                ll->points = {{c.p1x, c.p1y}, {c.p2x, c.y}, {c.p3x, c.y}};
                ll->silent = true; ll->z = seriesModel.z() + 1;
                ll->style.stroke = zr::Paint::solid(c.col);
                ll->style.lineWidth = 1.0f;
            }
            zr::Style ls;
            ls.fontFamily = ctx.ecModel.fontFamily();
            ls.fontSize = labelFontSize;
            ls.textAlign = c.rightSide ? zr::TextAlign::Left : zr::TextAlign::Right;
            ls.textVerticalAlign = zr::TextVerticalAlign::Middle;
            ls.textFill = textCol;
            ls.hasTextFill = true;
            util::emitRichOrPlainText(*group, c.text, c.p3x + (c.rightSide ? 4.0f : -4.0f), c.y,
                                      ls, seriesModel.z() + 2, richOpt, true);
        }
    };
    relaxSideLabels(rightLabels);
    relaxSideLabels(leftLabels);

    ctx.storage.addRoot(group);
}

void renderRadar(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* rc = ctx.coordMgr.getRadar(seriesModel.radarIndex());
    if (!rc || rc->indicators.empty()) return;

    const bool hasArea = seriesModel.has("areaStyle", true);
    const auto areaStyle = seriesModel.getModel("areaStyle");
    const float defaultAreaAlpha = hasArea ? areaStyle.getFloat("opacity", 0.25f, true) : 0.18f;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-radar-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& item = seriesModel.data().item(i);
        if (item.filteredOut || item.values.empty()) continue;

        const zr::Color col = item.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
        const std::string itemSeries = !item.name.empty() ? item.name : seriesModel.name();
        const std::size_t count = (std::min)(item.values.size(), rc->indicators.size());
        if (count < 3) continue;

        std::vector<zr::Vec2> pts;
        pts.reserve(count);
        for (std::size_t k = 0; k < count; ++k) {
            const double val = item.values[k];
            const zr::Vec2 target = rc->dataToPoint(k, val);
            pts.push_back({
                rc->cx + (target.x - rc->cx) * ctx.animProgress,
                rc->cy + (target.y - rc->cy) * ctx.animProgress
            });
        }

        auto* poly = group->addNew<zr::Polygon>();
        poly->points = pts;
        poly->silent = true;
        poly->z = seriesModel.z();
        poly->style.fill = zr::Paint::solid(util::withAlpha(col, defaultAreaAlpha));
        poly->style.stroke = zr::Paint::solid(col);
        poly->style.lineWidth = 2.0f;

        // Interactive vertex circles for each indicator
        for (std::size_t k = 0; k < count; ++k) {
            auto* dot = group->addNew<zr::Circle>();
            dot->cx = pts[k].x;
            dot->cy = pts[k].y;
            dot->r = 4.5f;
            dot->z = seriesModel.z() + 1;
            dot->style.fill = zr::Paint::solid(col);
            dot->style.stroke = zr::Paint::solid(zr::Color::White);
            dot->style.lineWidth = 1.4f;
            const std::string indId = rc->indicators[k].name;
            dot->ecData.hasDatum = true;
            dot->ecData.seriesIndex = seriesModel.seriesIndex();
            dot->ecData.dataIndex = static_cast<int>(k);
            dot->ecData.dataId = indId;
            dot->ecData.dataName = indId;
            dot->ecData.seriesName = itemSeries;
            dot->ecData.value = item.values[k];
            applyDatumInteractionState(*dot, ctx, indId, itemSeries, col);
        }
    }

    ctx.storage.addRoot(group);
}

void renderGauge(const SeriesModel& seriesModel, RenderContext& ctx) {
    float cx = ctx.width * 0.5f;
    float cy = ctx.height * 0.56f;
    if (const auto* c = seriesModel.getRaw("center", true); c && c->is_array() && c->size() >= 2) {
        cx = static_cast<float>(util::parsePercent((*c)[0], ctx.width, cx));
        cy = static_cast<float>(util::parsePercent((*c)[1], ctx.height, cy));
    }
    const float minDim = (std::min)(ctx.width, ctx.height);
    const float radius = seriesModel.has("radius", true)
        ? static_cast<float>(util::parsePercent(*seriesModel.getRaw("radius", true), minDim * 0.5f, minDim * 0.38))
        : minDim * 0.38f;

    const float startDeg = seriesModel.getFloat("startAngle", 225.0f, true);
    const float endDeg = seriesModel.getFloat("endAngle", -45.0f, true);
    const double minVal = seriesModel.getNumber("min", 0.0, true);
    const double maxVal = seriesModel.getNumber("max", 100.0, true);
    const int splitNum = (std::max)(2, seriesModel.getInt("splitNumber", 10, true));

    // Convert ECharts CCW degrees (0=right, 90=top) to screen radians (0=right, +pi/2=down)
    const float startRad = -startDeg * kPi / 180.0f;
    const float endRad = -endDeg * kPi / 180.0f;
    const float totalSpan = endRad - startRad; // positive clockwise

    const zr::Color primary = seriesModel.data().seriesColor;
    const auto axisLineM = seriesModel.getModel("axisLine");
    const auto lineStyleM = axisLineM.getModel("lineStyle");
    const float trackW = lineStyleM.getFloat("width", 12.0f, true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-gauge-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    // 1. Background arc track (supports ECharts multi-color zone segments: axisLine.lineStyle.color: [[0.3, "#67e0e3"], ...])
    bool drewZoneSegments = false;
    if (const auto* colorZones = lineStyleM.getRaw("color", true); colorZones && colorZones->is_array() && !colorZones->empty()) {
        float prevFrac = 0.0f;
        for (const auto& z : *colorZones) {
            if (!z.is_array() || z.size() < 2 || !z[0].is_number() || !z[1].is_string()) continue;
            const float nextFrac = std::clamp(z[0].get<float>(), prevFrac, 1.0f);
            if (nextFrac > prevFrac) {
                auto* seg = group->addNew<zr::Sector>();
                seg->cx = cx; seg->cy = cy;
                seg->r0 = (std::max)(2.0f, radius - trackW);
                seg->r = radius;
                seg->startAngle = startRad + totalSpan * prevFrac;
                seg->endAngle = startRad + totalSpan * nextFrac;
                seg->clockwise = true;
                seg->silent = true; seg->z = seriesModel.z();
                seg->style.fill = zr::Paint::solid(util::parseColor(z[1].get_ref<const std::string&>()).value_or(primary));
                drewZoneSegments = true;
                prevFrac = nextFrac;
            }
        }
    }
    if (!drewZoneSegments) {
        auto* track = group->addNew<zr::Sector>();
        track->cx = cx; track->cy = cy;
        track->r0 = (std::max)(2.0f, radius - trackW);
        track->r = radius;
        track->startAngle = startRad;
        track->endAngle = endRad;
        track->clockwise = true;
        track->silent = true; track->z = seriesModel.z();
        track->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.splitLineColor(), 0.75f));
    }

    // 2. Collect gauge data items (supports single or multi-pointer / multi-progress gauges)
    struct GaugeDatum {
        int index = 0;
        double val = 0.0;
        float angle = 0.0f;
        float animRatio = 0.0f;
        std::string name;
        std::string id;
        zr::Color color;
        Option rawItem;
    };
    std::vector<GaugeDatum> items;
    if (!seriesModel.data().empty()) {
        for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
            const auto& d = seriesModel.data().item(i);
            if (d.filteredOut) continue;
            const double v = std::isfinite(d.primaryValue()) ? d.primaryValue() : minVal;
            const double clamped = std::clamp((v - minVal) / (std::max)(1e-9, maxVal - minVal), 0.0, 1.0);
            const float ar = static_cast<float>(clamped) * ctx.animProgress;
            const zr::Color col = (seriesModel.data().count() > 1)
                ? d.visualColor.value_or(ctx.ecModel.getPaletteColor(i))
                : d.visualColor.value_or(primary);
            items.push_back({
                static_cast<int>(i), v, startRad + totalSpan * ar, ar,
                d.name, !d.id.empty() ? d.id : (d.name.empty() ? ("gauge_" + std::to_string(i)) : d.name),
                col, d.rawItem
            });
        }
    }
    if (items.empty()) {
        items.push_back({0, minVal, startRad, 0.0f, "", "gauge", primary, Option::object()});
    }

    const auto progressM = seriesModel.getModel("progress");
    const bool showProgress = progressM.getBool("show", true, true);
    const bool roundCap = progressM.getBool("roundCap", false, true);
    const float progW = progressM.getFloat("width", trackW, true);
    const bool overlapProg = progressM.getBool("overlap", true, true);
    if (showProgress) {
        const float ringStride = (!overlapProg && items.size() > 1)
            ? (std::max)(4.0f, progW / static_cast<float>(items.size()))
            : progW;
        for (std::size_t idx = 0; idx < items.size(); ++idx) {
            const auto& gd = items[idx];
            if (gd.animRatio <= 0.002f) continue;
            const float rOuter = overlapProg ? radius : (radius - static_cast<float>(idx) * ringStride);
            const float rInner = (std::max)(2.0f, rOuter - (overlapProg ? progW : (ringStride - 1.5f)));
            auto* prog = group->addNew<zr::Sector>();
            prog->cx = cx; prog->cy = cy;
            prog->r0 = rInner;
            prog->r = rOuter;
            prog->startAngle = startRad;
            prog->endAngle = gd.angle;
            prog->clockwise = true;
            if (roundCap) prog->cornerRadius = (rOuter - rInner) * 0.45f;
            prog->z = seriesModel.z() + 1;
            prog->style.fill = zr::Paint::solid(gd.color);
            prog->ecData.hasDatum = true;
            prog->ecData.seriesIndex = seriesModel.seriesIndex();
            prog->ecData.dataIndex = gd.index;
            prog->ecData.dataId = gd.id;
            prog->ecData.dataName = gd.name;
            prog->ecData.seriesName = seriesModel.name();
            prog->ecData.value = gd.val;
            applyDatumInteractionState(*prog, ctx, gd.id, seriesModel.name(), gd.color);
        }
    }

    // 3. Split ticks, minor axisTicks & labels
    const auto axisTickM = seriesModel.getModel("axisTick");
    const bool showMinorTicks = axisTickM.getBool("show", true, true);
    const int minorSplit = (std::max)(2, axisTickM.getInt("splitNumber", 5, true));
    for (int s = 0; s <= splitNum; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(splitNum);
        const float a = startRad + totalSpan * t;
        const float rOuter = radius - trackW - 4.0f;
        const float rInner = rOuter - 8.0f;
        auto* tick = group->addNew<zr::Line>();
        tick->x1 = cx + rOuter * std::cos(a); tick->y1 = cy + rOuter * std::sin(a);
        tick->x2 = cx + rInner * std::cos(a); tick->y2 = cy + rInner * std::sin(a);
        tick->silent = true; tick->z = seriesModel.z() + 1;
        tick->style.stroke = zr::Paint::solid(ctx.ecModel.axisLineColor());
        tick->style.lineWidth = 1.4f;

        if (showMinorTicks && s < splitNum) {
            for (int k = 1; k < minorSplit; ++k) {
                const float mt = (static_cast<float>(s) + static_cast<float>(k) / static_cast<float>(minorSplit)) /
                                 static_cast<float>(splitNum);
                const float ma = startRad + totalSpan * mt;
                auto* mtick = group->addNew<zr::Line>();
                mtick->x1 = cx + rOuter * std::cos(ma); mtick->y1 = cy + rOuter * std::sin(ma);
                mtick->x2 = cx + (rOuter - 4.0f) * std::cos(ma); mtick->y2 = cy + (rOuter - 4.0f) * std::sin(ma);
                mtick->silent = true; mtick->z = seriesModel.z() + 1;
                mtick->style.stroke = zr::Paint::solid(util::withAlpha(ctx.ecModel.axisLineColor(), 0.6f));
                mtick->style.lineWidth = 0.9f;
            }
        }

        const double tickVal = minVal + (maxVal - minVal) * static_cast<double>(t);
        const float rLbl = rInner - 12.0f;
        auto* lbl = group->addNew<zr::Text>();
        lbl->text = util::formatNumber(tickVal, 0);
        lbl->tx = cx + rLbl * std::cos(a);
        lbl->ty = cy + rLbl * std::sin(a);
        lbl->silent = true; lbl->z = seriesModel.z() + 2;
        lbl->style.fontFamily = ctx.ecModel.fontFamily();
        lbl->style.fontSize = 10.5f;
        lbl->style.textAlign = zr::TextAlign::Center;
        lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        lbl->style.textFill = ctx.ecModel.axisLabelColor();
        lbl->style.hasTextFill = true;
    }

    // 4. Tapered needle pointer(s) & center anchor (respects pointer.show, pointer.length/width, anchor)
    const auto pointerM = seriesModel.getModel("pointer");
    const bool showPointer = pointerM.getBool("show", true, true);
    if (showPointer) {
        float needleLen = radius * 0.68f;
        if (const auto* lenOpt = pointerM.getRaw("length", true)) {
            needleLen = static_cast<float>(util::parsePercent(*lenOpt, radius, needleLen));
        }
        const float tailLen = radius * 0.14f;
        const float halfBase = (std::max)(2.0f, pointerM.getFloat("width", 9.0f, true) * 0.5f);
        for (const auto& gd : items) {
            const float cosA = std::cos(gd.angle), sinA = std::sin(gd.angle);
            const float perpX = -sinA, perpY = cosA;
            auto* needle = group->addNew<zr::Polygon>();
            needle->points = {
                {cx + needleLen * cosA, cy + needleLen * sinA},
                {cx + perpX * halfBase, cy + perpY * halfBase},
                {cx - tailLen * cosA, cy - tailLen * sinA},
                {cx - perpX * halfBase, cy - perpY * halfBase}
            };
            needle->z = seriesModel.z() + 3;
            needle->style.fill = zr::Paint::solid(gd.color);
            needle->ecData.hasDatum = true;
            needle->ecData.seriesIndex = seriesModel.seriesIndex();
            needle->ecData.dataIndex = gd.index;
            needle->ecData.dataId = gd.id;
            needle->ecData.dataName = gd.name;
            needle->ecData.seriesName = seriesModel.name();
            needle->ecData.value = gd.val;
        }
    }

    const auto anchorM = seriesModel.getModel("anchor");
    if (anchorM.getBool("show", showPointer, true)) {
        const auto ais = anchorM.getModel("itemStyle");
        auto* pivot = group->addNew<zr::Circle>();
        pivot->cx = cx; pivot->cy = cy;
        pivot->r = (std::max)(3.0f, anchorM.getFloat("size", 11.0f, true) * 0.5f);
        pivot->silent = true; pivot->z = seriesModel.z() + 4;
        pivot->style.fill = zr::Paint::solid(ais.getColor("color", true).value_or(zr::Color::White));
        pivot->style.stroke = zr::Paint::solid(ais.getColor("borderColor", true).value_or(primary));
        pivot->style.lineWidth = ais.getFloat("borderWidth", 2.0f, true);
    }

    // 5. Title & Detail readout(s)
    const auto detailM = seriesModel.getModel("detail");
    const bool showDetail = detailM.getBool("show", true, true);
    const std::string detailFmt = detailM.getString("formatter", "", true);
    const float detailFs = detailM.getFloat("fontSize", items.size() > 1 ? 15.0f : 22.0f, true);
    const float spreadStep = items.size() > 1 ? (radius * 1.1f / static_cast<float>(items.size())) : 0.0f;

    for (std::size_t idx = 0; idx < items.size(); ++idx) {
        const auto& gd = items[idx];
        const float dxOff = items.size() > 1
            ? (static_cast<float>(idx) - static_cast<float>(items.size() - 1) * 0.5f) * spreadStep
            : 0.0f;
        float txPos = cx + dxOff;
        float tyTitle = cy + radius * 0.42f;
        float tyDetail = cy + radius * 0.68f;
        if (gd.rawItem.is_object() && gd.rawItem.contains("title") && gd.rawItem["title"].is_object() &&
            gd.rawItem["title"].contains("offsetCenter") && gd.rawItem["title"]["offsetCenter"].is_array() &&
            gd.rawItem["title"]["offsetCenter"].size() >= 2) {
            txPos = cx + static_cast<float>(util::parsePercent(gd.rawItem["title"]["offsetCenter"][0], radius, 0.0));
            tyTitle = cy + static_cast<float>(util::parsePercent(gd.rawItem["title"]["offsetCenter"][1], radius, radius * 0.42));
        }
        if (gd.rawItem.is_object() && gd.rawItem.contains("detail") && gd.rawItem["detail"].is_object() &&
            gd.rawItem["detail"].contains("offsetCenter") && gd.rawItem["detail"]["offsetCenter"].is_array() &&
            gd.rawItem["detail"]["offsetCenter"].size() >= 2) {
            tyDetail = cy + static_cast<float>(util::parsePercent(gd.rawItem["detail"]["offsetCenter"][1], radius, radius * 0.68));
        }
        if (!gd.name.empty()) {
            auto* title = group->addNew<zr::Text>();
            title->text = gd.name;
            title->tx = txPos; title->ty = tyTitle;
            title->silent = true; title->z = seriesModel.z() + 4;
            title->style.fontFamily = ctx.ecModel.fontFamily();
            title->style.fontSize = items.size() > 1 ? 11.0f : 13.0f;
            title->style.textAlign = zr::TextAlign::Center;
            title->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            title->style.textFill = ctx.ecModel.axisLabelColor();
            title->style.hasTextFill = true;
        }
        if (showDetail) {
            auto* det = group->addNew<zr::Text>();
            det->text = detailFmt.empty()
                ? util::formatNumber(gd.val, 1)
                : util::formatTemplate(detailFmt, seriesModel.name(), gd.name, util::formatNumber(gd.val, 1));
            det->tx = txPos; det->ty = tyDetail;
            det->silent = true; det->z = seriesModel.z() + 4;
            det->style.fontFamily = ctx.ecModel.fontFamily();
            det->style.fontSize = detailFs;
            det->style.fontBold = true;
            det->style.textAlign = zr::TextAlign::Center;
            det->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            det->style.textFill = items.size() > 1 ? gd.color : ctx.ecModel.textColor();
            det->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

namespace {

TreeNode* findSunburstNode(TreeNode& node, const std::string& targetId) {
    if (node.id == targetId || node.name == targetId) return &node;
    for (auto& ch : node.children) {
        if (auto* found = findSunburstNode(*ch, targetId)) return found;
    }
    return nullptr;
}

void emitSunburstNode(const TreeNode& node,
                      const SeriesModel& seriesModel,
                      RenderContext& ctx,
                      zr::Group& group,
                      float cx, float cy,
                      const zr::Color& inheritedColor,
                      int baseDepth,
                      bool allowDrillDown) {
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const auto& ch = *node.children[i];
        const int relDepth = ch.depth - baseDepth;
        zr::Color col = (relDepth <= 1)
            ? ctx.ecModel.getPaletteColor(i)
            : util::liftColor(inheritedColor, 0.14f * static_cast<float>(relDepth - 1));
        if (ch.rawItem.is_object() && ch.rawItem.contains("itemStyle") &&
            ch.rawItem["itemStyle"].is_object() && ch.rawItem["itemStyle"].contains("color")) {
            col = util::parseColor(ch.rawItem["itemStyle"].value("color", std::string{})).value_or(col);
        }

        const float a0 = ch.startAngle;
        const float a1 = ch.startAngle + (ch.endAngle - ch.startAngle) * ctx.animProgress;
        auto* sec = group.addNew<zr::Sector>();
        sec->cx = cx; sec->cy = cy;
        sec->r0 = ch.r0; sec->r = ch.r;
        sec->startAngle = a0; sec->endAngle = a1;
        sec->clockwise = true;
        sec->z = seriesModel.z();
        sec->style.fill = zr::Paint::solid(col);
        sec->style.stroke = zr::Paint::solid(zr::Color::White);
        sec->style.lineWidth = 1.5f;
        sec->ecData.hasDatum = true;
        sec->ecData.isSunburstDrillable = allowDrillDown && !ch.isLeaf();
        sec->ecData.seriesIndex = seriesModel.seriesIndex();
        sec->ecData.dataIndex = ch.dataIndex;
        sec->ecData.dataId = ch.id;
        sec->ecData.dataName = ch.name;
        sec->ecData.seriesName = seriesModel.name();
        sec->ecData.value = ch.value;
        applyDatumInteractionState(*sec, ctx, ch.id, seriesModel.name(), col);

        const float span = ch.endAngle - ch.startAngle;
        if (!ch.name.empty() && span > 0.22f && (ch.r - ch.r0) > 16.0f) {
            const float midA = (ch.startAngle + ch.endAngle) * 0.5f;
            const float midR = (ch.r0 + ch.r) * 0.5f;
            const std::string rotMode = seriesModel.getModel("label").getString("rotate", "", true);
            auto* lbl = group.addNew<zr::Text>();
            lbl->text = ch.name;
            lbl->tx = cx + midR * std::cos(midA);
            lbl->ty = cy + midR * std::sin(midA);
            if (rotMode == "radial") {
                float rot = midA;
                if (std::cos(midA) < 0.0f) rot += kPi;
                lbl->originX = lbl->tx; lbl->originY = lbl->ty;
                lbl->rotation = rot;
            } else if (rotMode == "tangential") {
                float rot = midA + kPi * 0.5f;
                if (std::sin(midA) > 0.0f) rot -= kPi;
                lbl->originX = lbl->tx; lbl->originY = lbl->ty;
                lbl->rotation = rot;
            }
            lbl->silent = true; lbl->z = seriesModel.z() + 2;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = 10.5f;
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = zr::Color::White;
            lbl->style.hasTextFill = true;
        }

        emitSunburstNode(ch, seriesModel, ctx, group, cx, cy, col, baseDepth, allowDrillDown);
    }
}

} // namespace

void renderSunburst(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array()) return;

    auto root = Tree::fromOption(*rawData);
    if (!root || root->children.empty()) return;

    const std::string nodeClickMode = seriesModel.getString("nodeClick", "rootToNode", true);
    const bool allowDrillDown = (nodeClickMode == "rootToNode");

    TreeNode* activeRoot = root.get();
    const std::string targetRootId = ctx.ecModel.sunburstRootId(seriesModel.seriesIndex());
    if (!targetRootId.empty()) {
        if (TreeNode* found = findSunburstNode(*root, targetRootId);
            found && !found->children.empty()) {
            activeRoot = found;
        }
    }

    const float cx = ctx.width * 0.5f;
    const float cy = ctx.height * 0.54f;
    const float minDim = (std::min)(ctx.width, ctx.height);
    float r0 = minDim * 0.08f;
    float rMax = minDim * 0.42f;
    if (const auto* rad = seriesModel.getRaw("radius", true)) {
        if (rad->is_array() && rad->size() >= 2) {
            r0 = static_cast<float>(util::parsePercent((*rad)[0], minDim * 0.5f, r0));
            rMax = static_cast<float>(util::parsePercent((*rad)[1], minDim * 0.5f, rMax));
        } else {
            rMax = static_cast<float>(util::parsePercent(*rad, minDim * 0.5f, rMax));
        }
    }
    if (activeRoot != root.get()) {
        r0 = (std::max)(r0, minDim * 0.09f);
    }

    layout::computeSunburstLayout(*activeRoot, r0, rMax);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-sunburst-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    emitSunburstNode(*activeRoot, seriesModel, ctx, *group, cx, cy, ctx.ecModel.getPaletteColor(0),
                     activeRoot->depth, allowDrillDown);

    // Center go-up button when drilled into a subtree
    if (activeRoot != root.get()) {
        const std::string parentId = (activeRoot->parent && activeRoot->parent->name != "__root__")
            ? activeRoot->parent->id : std::string{};
        auto* backCircle = group->addNew<zr::Circle>();
        backCircle->cx = cx; backCircle->cy = cy; backCircle->r = (std::max)(12.0f, r0 - 2.0f);
        backCircle->z = seriesModel.z() + 3;
        backCircle->style.fill = zr::Paint::solid(zr::Color(0.95f, 0.96f, 0.98f, 0.95f));
        backCircle->style.stroke = zr::Paint::solid(ctx.ecModel.axisLineColor());
        backCircle->style.lineWidth = 1.2f;
        backCircle->ecData.isSunburstBack = true;
        backCircle->ecData.seriesIndex = seriesModel.seriesIndex();
        backCircle->ecData.dataId = parentId;
        backCircle->ecData.dataName = activeRoot->name;

        auto* backLbl = group->addNew<zr::Text>();
        backLbl->text = activeRoot->name.empty() ? "Up" : activeRoot->name;
        backLbl->tx = cx; backLbl->ty = cy;
        backLbl->silent = true; backLbl->z = seriesModel.z() + 4;
        backLbl->style.fontFamily = ctx.ecModel.fontFamily();
        backLbl->style.fontSize = 10.0f;
        backLbl->style.fontBold = true;
        backLbl->style.textAlign = zr::TextAlign::Center;
        backLbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        backLbl->style.textFill = ctx.ecModel.textColor();
        backLbl->style.hasTextFill = true;
    }

    ctx.storage.addRoot(group);
}

} // namespace gChart::chart
