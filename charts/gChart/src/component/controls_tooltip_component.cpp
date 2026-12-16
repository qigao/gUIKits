#include "gChart/component/components.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/layout.h"
#include "gChart/util/number.h"
#include "gChart/util/symbol.h"
#include "gChart/visual/visual.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace gChart::component {

namespace {
constexpr float kPi = 3.14159265358979323846f;

std::vector<float> parseLineDash(const Option& lineStyleOpt) {
    if (!lineStyleOpt.is_object() || !lineStyleOpt.contains("type")) return {};
    const auto& t = lineStyleOpt["type"];
    if (t.is_string()) {
        const auto& s = t.get_ref<const std::string&>();
        if (s == "dashed") return {5.0f, 4.0f};
        if (s == "dotted") return {2.0f, 3.0f};
    } else if (t.is_array()) {
        std::vector<float> out;
        for (const auto& v : t) {
            if (v.is_number()) out.push_back(v.get<float>());
        }
        return out;
    }
    return {};
}

} // namespace

void renderVisualMap(RenderContext& ctx) {
    const auto& vms = ctx.ecModel.getComponents("visualMap");
    if (vms.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-visualmap";
    group->z = 12;

    const auto& vmStates = ctx.ecModel.visualMapStates();
    for (std::size_t vmIdx = 0; vmIdx < vms.size(); ++vmIdx) {
        const auto& vm = vms[vmIdx];
        if (!vm->getBool("show", true, true)) continue;
        visual::VisualMapping mapping;
        mapping.initFromModel(*vm, ctx.ecModel);

        const std::string orient = vm->getString("orient", "vertical", true);
        const bool isVertical = (orient != "horizontal");
        const float barW = vm->getFloat("itemWidth", isVertical ? 14.0f : 140.0f, true);
        const float barH = vm->getFloat("itemHeight", isVertical ? 110.0f : 12.0f, true);

        float x = 14.0f;
        float y = ctx.height - barH - 22.0f;
        if (vm->has("left", true)) {
            const auto& l = *vm->getRaw("left", true);
            if (l.is_string() && l == "center") x = (ctx.width - barW) * 0.5f;
            else if (l.is_string() && l == "right") x = ctx.width - barW - 18.0f;
            else x = static_cast<float>(util::parsePercent(l, ctx.width, 14.0));
        } else if (vm->has("right", true)) {
            x = ctx.width - barW - static_cast<float>(util::parsePercent(*vm->getRaw("right", true), ctx.width, 14.0));
        }
        if (vm->has("top", true)) {
            y = static_cast<float>(util::parsePercent(*vm->getRaw("top", true), ctx.height, y));
        } else if (vm->has("bottom", true)) {
            y = ctx.height - barH - static_cast<float>(util::parsePercent(*vm->getRaw("bottom", true), ctx.height, 16.0));
        }

        if (mapping.mode == visual::VisualMapping::Mode::Piecewise && !mapping.pieces.empty()) {
            float py = y;
            for (std::size_t pIdx = 0; pIdx < mapping.pieces.size(); ++pIdx) {
                const auto& piece = mapping.pieces[pIdx];
                const bool selected = ctx.ecModel.isVisualMapPieceSelected(static_cast<int>(vmIdx), static_cast<int>(pIdx));
                const std::string lblTxt = !piece.label.empty()
                    ? piece.label
                    : (util::formatNumber(piece.min, 0) + " - " + util::formatNumber(piece.max, 0));
                const float hitW = 24.0f + static_cast<float>(lblTxt.size()) * 6.5f;

                auto* hitBox = group->addNew<zr::Rect>();
                hitBox->rx = x - 2.0f; hitBox->ry = py - 2.0f;
                hitBox->width = hitW; hitBox->height = 14.0f;
                hitBox->silent = false; hitBox->z = 12;
                hitBox->style.fill = zr::Paint::solid(zr::Color(0, 0, 0, 0.001f));
                hitBox->ecData.isVisualMapPiece = true;
                hitBox->ecData.componentIndex = static_cast<int>(vmIdx);
                hitBox->ecData.dataIndex = static_cast<int>(pIdx);
                hitBox->ecData.dataName = lblTxt;

                auto* sw = group->addNew<zr::Rect>();
                sw->rx = x; sw->ry = py; sw->width = 14.0f; sw->height = 10.0f;
                sw->setRadius(2.0f); sw->silent = true; sw->z = 12;
                sw->style.fill = zr::Paint::solid(selected ? piece.color : zr::Color(0.75f, 0.77f, 0.80f, 0.45f));

                auto* lbl = group->addNew<zr::Text>();
                lbl->text = lblTxt;
                lbl->tx = x + 18.0f; lbl->ty = py + 5.0f;
                lbl->silent = true; lbl->z = 12;
                lbl->style.fontFamily = ctx.ecModel.fontFamily();
                lbl->style.fontSize = 10.5f;
                lbl->style.textAlign = zr::TextAlign::Left;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                lbl->style.textFill = selected
                    ? ctx.ecModel.axisLabelColor()
                    : util::withAlpha(ctx.ecModel.axisLabelColor(), 0.4f);
                lbl->style.hasTextFill = true;
                py += 16.0f;
            }
        } else {
            const bool hasState = vmIdx < vmStates.size();
            const double activeMin = (hasState && vmStates[vmIdx].hasRange) ? vmStates[vmIdx].rangeMin : mapping.minVal;
            const double activeMax = (hasState && vmStates[vmIdx].hasRange) ? vmStates[vmIdx].rangeMax : mapping.maxVal;
            const bool calculable = vm->getBool("calculable", false, true) || (hasState && vmStates[vmIdx].hasRange);

            // Continuous gradient segmented bar
            constexpr int kSteps = 20;
            for (int s = 0; s < kSteps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(kSteps - 1);
                const double val = mapping.minVal + (mapping.maxVal - mapping.minVal) *
                    (isVertical ? (1.0f - t) : t);
                const bool inActive = (val >= activeMin - 1e-6 && val <= activeMax + 1e-6);
                auto* seg = group->addNew<zr::Rect>();
                if (!isVertical) {
                    const float segW = barW / static_cast<float>(kSteps);
                    seg->rx = x + s * segW; seg->ry = y; seg->width = segW + 0.5f; seg->height = barH;
                } else {
                    const float segH = barH / static_cast<float>(kSteps);
                    seg->rx = x; seg->ry = y + s * segH; seg->width = barW; seg->height = segH + 0.5f;
                }
                seg->silent = true; seg->z = 12;
                seg->style.fill = zr::Paint::solid(inActive
                    ? mapping.mapColor(val)
                    : zr::Color(0.78f, 0.80f, 0.84f, 0.45f));
            }

            if (calculable) {
                const double span = (std::max)(1e-9, mapping.maxVal - mapping.minVal);
                const float minNorm = static_cast<float>(std::clamp((activeMin - mapping.minVal) / span, 0.0, 1.0));
                const float maxNorm = static_cast<float>(std::clamp((activeMax - mapping.minVal) / span, 0.0, 1.0));
                auto addVmHandle = [&](float norm, int kind) {
                    auto* h = group->addNew<zr::Rect>();
                    if (isVertical) {
                        const float hy = y + (1.0f - norm) * barH;
                        h->rx = x - 3.0f; h->ry = hy - 4.0f;
                        h->width = barW + 6.0f; h->height = 8.0f;
                    } else {
                        const float hx = x + norm * barW;
                        h->rx = hx - 4.0f; h->ry = y - 3.0f;
                        h->width = 8.0f; h->height = barH + 6.0f;
                    }
                    h->setRadius(2.0f); h->z = 13;
                    h->style.fill = zr::Paint::solid(zr::Color::White);
                    h->style.stroke = zr::Paint::solid(ctx.ecModel.getPaletteColor(0));
                    h->style.lineWidth = 1.5f;
                    h->ecData.isVisualMapHandle = true;
                    h->ecData.isVisualMapVertical = isVertical;
                    h->ecData.componentIndex = static_cast<int>(vmIdx);
                    h->ecData.visualMapHandleKind = kind;
                };
                addVmHandle(minNorm, 1);
                addVmHandle(maxNorm, 2);
            }

            auto* minLbl = group->addNew<zr::Text>();
            minLbl->text = util::formatNumber(activeMin, 0);
            minLbl->tx = !isVertical ? (x - 4.0f) : (x + barW * 0.5f);
            minLbl->ty = !isVertical ? (y + barH * 0.5f) : (y + barH + 10.0f);
            minLbl->silent = true; minLbl->z = 12;
            minLbl->style.fontFamily = ctx.ecModel.fontFamily();
            minLbl->style.fontSize = 10.5f;
            minLbl->style.textAlign = !isVertical ? zr::TextAlign::Right : zr::TextAlign::Center;
            minLbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            minLbl->style.textFill = ctx.ecModel.axisLabelColor();
            minLbl->style.hasTextFill = true;

            auto* maxLbl = group->addNew<zr::Text>();
            maxLbl->text = util::formatNumber(activeMax, 0);
            maxLbl->tx = !isVertical ? (x + barW + 4.0f) : (x + barW * 0.5f);
            maxLbl->ty = !isVertical ? (y + barH * 0.5f) : (y - 10.0f);
            maxLbl->silent = true; maxLbl->z = 12;
            maxLbl->style.fontFamily = ctx.ecModel.fontFamily();
            maxLbl->style.fontSize = 10.5f;
            maxLbl->style.textAlign = !isVertical ? zr::TextAlign::Left : zr::TextAlign::Center;
            maxLbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            maxLbl->style.textFill = ctx.ecModel.axisLabelColor();
            maxLbl->style.hasTextFill = true;
        }
    }
    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

void renderDataZoom(RenderContext& ctx) {
    const auto& dzComps = ctx.ecModel.getComponents("dataZoom");
    const auto& windows = ctx.ecModel.zoomWindows();
    if (dzComps.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-datazoom";
    group->z = 11;

    for (std::size_t i = 0; i < dzComps.size() && i < windows.size(); ++i) {
        const auto& dz = dzComps[i];
        if (dz->getString("type", "slider", true) != "slider") continue;
        if (!dz->getBool("show", true, true)) continue;

        const bool isVertical = dz->getString("orient", "", true) == "vertical" ||
                                (dz->has("yAxisIndex", true) && !dz->has("xAxisIndex", true));
        const float sNorm = static_cast<float>(std::clamp(windows[i].start, 0.0, 100.0) * 0.01);
        const float eNorm = static_cast<float>(std::clamp(windows[i].end, 0.0, 100.0) * 0.01);

        if (isVertical) {
            const float trackW = dz->getFloat("width", 20.0f, true);
            const float trackX = ctx.width - trackW - 6.0f;
            const float trackY = 48.0f;
            const float trackH = (std::max)(80.0f, ctx.height - 96.0f);
            const float selY = trackY + (1.0f - eNorm) * trackH;
            const float selH = (std::max)(8.0f, (eNorm - sNorm) * trackH);

            auto* track = group->addNew<zr::Rect>();
            track->rx = trackX; track->ry = trackY; track->width = trackW; track->height = trackH;
            track->setRadius(3.0f); track->z = 11;
            track->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.splitLineColor(), 0.35f));
            track->style.stroke = zr::Paint::solid(ctx.ecModel.splitLineColor());
            track->style.lineWidth = 1.0f;

            auto* filler = group->addNew<zr::Rect>();
            filler->rx = trackX; filler->ry = selY; filler->width = trackW; filler->height = selH;
            filler->z = 11;
            filler->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.getPaletteColor(0), 0.22f));
            filler->style.stroke = zr::Paint::solid(util::withAlpha(ctx.ecModel.getPaletteColor(0), 0.55f));
            filler->style.lineWidth = 1.0f;
            filler->ecData.isDataZoomHandle = true;
            filler->ecData.isDataZoomVertical = true;
            filler->ecData.componentIndex = static_cast<int>(i);
            filler->ecData.dataZoomHandleKind = 3;

            auto addVHandle = [&](float hy, int kind) {
                auto* h = group->addNew<zr::Rect>();
                h->rx = trackX + 2.0f; h->ry = hy - 4.0f;
                h->width = trackW - 4.0f; h->height = 8.0f;
                h->setRadius(3.0f); h->z = 12;
                h->style.fill = zr::Paint::solid(zr::Color::White);
                h->style.stroke = zr::Paint::solid(ctx.ecModel.getPaletteColor(0));
                h->style.lineWidth = 1.5f;
                h->ecData.isDataZoomHandle = true;
                h->ecData.isDataZoomVertical = true;
                h->ecData.componentIndex = static_cast<int>(i);
                h->ecData.dataZoomHandleKind = kind;
            };
            addVHandle(selY, 2);        // top edge = end%
            addVHandle(selY + selH, 1); // bottom edge = start%
            continue;
        }

        const float trackX = 58.0f;
        const float trackW = (std::max)(80.0f, ctx.width - 82.0f);
        const float trackH = dz->getFloat("height", 24.0f, true);
        const float trackY = ctx.height - trackH - 8.0f;

        const float selX = trackX + sNorm * trackW;
        const float selW = (std::max)(8.0f, (eNorm - sNorm) * trackW);

        auto* track = group->addNew<zr::Rect>();
        track->rx = trackX; track->ry = trackY; track->width = trackW; track->height = trackH;
        track->setRadius(3.0f); track->z = 11;
        track->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.splitLineColor(), 0.35f));
        track->style.stroke = zr::Paint::solid(ctx.ecModel.splitLineColor());
        track->style.lineWidth = 1.0f;

        auto* filler = group->addNew<zr::Rect>();
        filler->rx = selX; filler->ry = trackY; filler->width = selW; filler->height = trackH;
        filler->z = 11;
        filler->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.getPaletteColor(0), 0.22f));
        filler->style.stroke = zr::Paint::solid(util::withAlpha(ctx.ecModel.getPaletteColor(0), 0.55f));
        filler->style.lineWidth = 1.0f;
        filler->ecData.isDataZoomHandle = true;
        filler->ecData.componentIndex = static_cast<int>(i);
        filler->ecData.dataZoomHandleKind = 3;

        auto addHandle = [&](float hx, int kind) {
            auto* h = group->addNew<zr::Rect>();
            h->rx = hx - 4.0f; h->ry = trackY + 2.0f;
            h->width = 8.0f; h->height = trackH - 4.0f;
            h->setRadius(3.0f); h->z = 12;
            h->style.fill = zr::Paint::solid(zr::Color::White);
            h->style.stroke = zr::Paint::solid(ctx.ecModel.getPaletteColor(0));
            h->style.lineWidth = 1.5f;
            h->ecData.isDataZoomHandle = true;
            h->ecData.componentIndex = static_cast<int>(i);
            h->ecData.dataZoomHandleKind = kind;
        };
        addHandle(selX, 1);
        addHandle(selX + selW, 2);
    }
    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

void renderMarkers(RenderContext& ctx, const SeriesModel& seriesModel, const Cartesian2D& cart) {
    auto group = std::make_shared<zr::Group>();
    group->id = "ec-markers-" + std::to_string(seriesModel.seriesIndex());
    group->z = 6;

    const zr::Color sColor = seriesModel.data().seriesColor;

    const bool isCandleSeries = (seriesModel.subType() == "candlestick" ||
                                 seriesModel.subType() == "k" ||
                                 seriesModel.subType() == "ohlc");
    auto resolveCandleDim = [&](const DataItem& d, std::size_t idx, const std::string& valueDim,
                                double& outX, double& outY) -> bool {
        if (d.filteredOut || d.values.empty()) return false;
        if (isCandleSeries && d.values.size() >= 4) {
            const std::size_t off = d.values.size() >= 5 ? 1 : 0;
            outX = (off == 1 && std::isfinite(d.values[0])) ? d.values[0] : static_cast<double>(idx);
            std::size_t cOff = 1; // default close
            if (valueDim == "open") cOff = 0;
            else if (valueDim == "close") cOff = 1;
            else if (valueDim == "lowest" || valueDim == "low" || valueDim == "min") cOff = 2;
            else if (valueDim == "highest" || valueDim == "high" || valueDim == "max") cOff = 3;
            outY = d.values[off + cOff];
            return std::isfinite(outY);
        }
        if (d.values.size() < 2 || !std::isfinite(d.values[1])) return false;
        outX = d.values[0];
        outY = d.values[1];
        return true;
    };

    // 1. markLine
    if (const auto* ml = seriesModel.getRaw("markLine", true); ml && ml->is_object() &&
        ml->contains("data") && (*ml)["data"].is_array()) {
        for (const auto& item : (*ml)["data"]) {
            // Support 2-point arbitrary coord markLine: [{coord:[x0,y0]}, {coord:[x1,y1]}]
            if (item.is_array() && item.size() >= 2 && item[0].is_object() && item[1].is_object() &&
                item[0].contains("coord") && item[1].contains("coord") &&
                item[0]["coord"].is_array() && item[1]["coord"].is_array() &&
                item[0]["coord"].size() >= 2 && item[1]["coord"].size() >= 2) {
                auto resolveAxisVal = [](const Axis* ax, const Option& v) -> double {
                    if (v.is_string() && ax && ax->type() == AxisType::Category) {
                        return static_cast<double>(static_cast<const OrdinalScale*>(ax->scale())->meta().getOrdinal(v.get_ref<const std::string&>()));
                    }
                    return util::tryToNumber(v).value_or(0.0);
                };
                const zr::Vec2 p0 = cart.dataToPoint(resolveAxisVal(cart.xAxis.get(), item[0]["coord"][0]),
                                                     resolveAxisVal(cart.yAxis.get(), item[0]["coord"][1]));
                const zr::Vec2 p1 = cart.dataToPoint(resolveAxisVal(cart.xAxis.get(), item[1]["coord"][0]),
                                                     resolveAxisVal(cart.yAxis.get(), item[1]["coord"][1]));
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = p0.x; ln->y1 = p0.y; ln->x2 = p1.x; ln->y2 = p1.y;
                ln->z = 6;
                ln->style.stroke = zr::Paint::solid(sColor);
                ln->style.lineWidth = 1.5f;
                ln->style.lineDash = {5.0f, 4.0f};
                continue;
            }
            if (!item.is_object()) continue;
            double yVal = std::numeric_limits<double>::quiet_NaN();
            double xVal = std::numeric_limits<double>::quiet_NaN();
            std::string label = item.value("name", std::string{});

            if (item.contains("type") && item["type"].is_string()) {
                const auto& t = item["type"].get_ref<const std::string&>();
                const std::string vDim = item.value("valueDim",
                    isCandleSeries ? (t == "max" ? std::string("highest") : (t == "min" ? std::string("lowest") : std::string("close"))) : std::string{});
                std::vector<double> vals;
                for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
                    double dx = 0.0, dy = 0.0;
                    if (resolveCandleDim(seriesModel.data().item(i), i, vDim, dx, dy)) vals.push_back(dy);
                }
                if (!vals.empty()) {
                    if (t == "min") yVal = *std::min_element(vals.begin(), vals.end());
                    else if (t == "max") yVal = *std::max_element(vals.begin(), vals.end());
                    else if (t == "average") {
                        double sum = 0.0;
                        for (double v : vals) sum += v;
                        yVal = sum / static_cast<double>(vals.size());
                    } else if (t == "median") {
                        std::sort(vals.begin(), vals.end());
                        const std::size_t m = vals.size() / 2;
                        yVal = (vals.size() % 2 == 1) ? vals[m] : (vals[m - 1] + vals[m]) * 0.5;
                    }
                }
                if (label.empty()) label = t;
            }
            if (item.contains("yAxis") && item["yAxis"].is_number()) yVal = item["yAxis"].get<double>();
            if (item.contains("xAxis")) {
                if (item["xAxis"].is_number()) {
                    xVal = item["xAxis"].get<double>();
                } else if (item["xAxis"].is_string() && cart.xAxis && cart.xAxis->type() == AxisType::Category) {
                    const int ord = static_cast<const OrdinalScale*>(cart.xAxis->scale())->meta()
                        .getOrdinal(item["xAxis"].get_ref<const std::string&>());
                    if (ord >= 0) xVal = static_cast<double>(ord);
                }
            }

            zr::Color lineCol = sColor;
            if (item.contains("lineStyle") && item["lineStyle"].is_object() && item["lineStyle"].contains("color")) {
                lineCol = util::parseColor(item["lineStyle"].value("color", std::string{})).value_or(lineCol);
            }

            if (std::isfinite(yVal) && cart.yAxis) {
                const float py = cart.yAxis->dataToCoord(yVal);
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = cart.rect.x; ln->y1 = py;
                ln->x2 = cart.rect.right(); ln->y2 = py;
                ln->z = 6;
                ln->style.stroke = zr::Paint::solid(lineCol);
                ln->style.lineWidth = 1.5f;
                ln->style.lineDash = {5.0f, 4.0f};
                ln->ecData.hasDatum = true;
                ln->ecData.seriesIndex = seriesModel.seriesIndex();
                ln->ecData.seriesName = seriesModel.name();
                ln->ecData.dataId = label.empty() ? util::formatNumber(yVal) : label;
                ln->ecData.dataName = ln->ecData.dataId;
                ln->ecData.value = yVal;

                auto* lbl = group->addNew<zr::Text>();
                lbl->text = label.empty() ? util::formatNumber(yVal) : (label + ": " + util::formatNumber(yVal));
                lbl->tx = cart.rect.right() - 4.0f;
                lbl->ty = py - 5.0f;
                lbl->silent = true; lbl->z = 7;
                lbl->style.fontFamily = ctx.ecModel.fontFamily();
                lbl->style.fontSize = 10.5f;
                lbl->style.textAlign = zr::TextAlign::Right;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Bottom;
                lbl->style.textFill = lineCol;
                lbl->style.hasTextFill = true;
            } else if (std::isfinite(xVal) && cart.xAxis) {
                const float px = cart.xAxis->dataToCoord(xVal);
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = px; ln->y1 = cart.rect.y;
                ln->x2 = px; ln->y2 = cart.rect.bottom();
                ln->z = 6;
                ln->style.stroke = zr::Paint::solid(lineCol);
                ln->style.lineWidth = 1.5f;
                ln->style.lineDash = {5.0f, 4.0f};
            }
        }
    }

    // 2. markPoint (supports min, max, average, category/numeric coord, custom symbol/symbolSize/color/label)
    if (const auto* mp = seriesModel.getRaw("markPoint", true); mp && mp->is_object() &&
        mp->contains("data") && (*mp)["data"].is_array()) {
        auto resolveMarkAxisPt = [](const Axis* ax, const Option& v) -> std::optional<double> {
            if (!ax) return std::nullopt;
            if (v.is_string() && ax->type() == AxisType::Category) {
                const int ord = static_cast<const OrdinalScale*>(ax->scale())->meta()
                    .getOrdinal(v.get_ref<const std::string&>());
                if (ord >= 0) return static_cast<double>(ord);
            }
            return util::tryToNumber(v);
        };
        const Model mpModel(*mp);
        const std::string defaultSym = mpModel.getString("symbol", "circle", true);
        const float defaultSymSize = mpModel.getFloat("symbolSize", 18.0f, true);
        const zr::Color defaultMpCol = mpModel.getModel("itemStyle").getColor("color", true).value_or(sColor);
        const std::string defaultLblFmt = mpModel.getModel("label").getString("formatter", "", true);

        for (const auto& item : (*mp)["data"]) {
            if (!item.is_object()) continue;
            double px = std::numeric_limits<double>::quiet_NaN();
            double py = std::numeric_limits<double>::quiet_NaN();
            std::string label = item.value("name", std::string{});
            std::string itemValText;
            if (item.contains("value") && item["value"].is_string()) {
                itemValText = item["value"].get<std::string>();
            } else if (item.contains("value") && item["value"].is_number()) {
                itemValText = util::formatNumber(item["value"].get<double>(), 1);
            }

            if (item.contains("type") && item["type"].is_string()) {
                const auto& t = item["type"].get_ref<const std::string&>();
                const std::string vDim = item.value("valueDim",
                    isCandleSeries ? (t == "max" ? std::string("highest") : (t == "min" ? std::string("lowest") : std::string("close"))) : std::string{});
                if (t == "average") {
                    double sumY = 0.0, sumX = 0.0;
                    std::size_t cnt = 0;
                    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
                        double dx = 0.0, dy = 0.0;
                        if (!resolveCandleDim(seriesModel.data().item(i), i, vDim, dx, dy)) continue;
                        sumX += dx;
                        sumY += dy;
                        ++cnt;
                    }
                    if (cnt > 0) {
                        px = sumX / static_cast<double>(cnt);
                        py = sumY / static_cast<double>(cnt);
                    }
                } else {
                    const bool isMax = (t == "max");
                    double best = isMax ? -1e30 : 1e30;
                    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
                        double dx = 0.0, dy = 0.0;
                        if (!resolveCandleDim(seriesModel.data().item(i), i, vDim, dx, dy)) continue;
                        if ((isMax && dy > best) || (!isMax && dy < best)) {
                            best = dy;
                            px = dx;
                            py = dy;
                        }
                    }
                }
            } else if (item.contains("coord") && item["coord"].is_array() && item["coord"].size() >= 2) {
                px = resolveMarkAxisPt(cart.xAxis.get(), item["coord"][0]).value_or(0.0);
                py = resolveMarkAxisPt(cart.yAxis.get(), item["coord"][1]).value_or(0.0);
            } else if (item.contains("xAxis") && item.contains("yAxis")) {
                px = resolveMarkAxisPt(cart.xAxis.get(), item["xAxis"]).value_or(0.0);
                py = resolveMarkAxisPt(cart.yAxis.get(), item["yAxis"]).value_or(0.0);
            }
            if (std::isfinite(px) && std::isfinite(py)) {
                const zr::Vec2 pt = cart.dataToPoint(px, py);
                const std::string sym = item.value("symbol", defaultSym);
                const float symSz = item.value("symbolSize", defaultSymSize);
                zr::Color mpCol = defaultMpCol;
                if (item.contains("itemStyle") && item["itemStyle"].is_object() && item["itemStyle"].contains("color")) {
                    mpCol = util::parseColor(item["itemStyle"].value("color", std::string{})).value_or(mpCol);
                }
                zr::Style st;
                st.fill = zr::Paint::solid(mpCol);
                st.stroke = zr::Paint::solid(zr::Color::White);
                st.lineWidth = 1.5f;
                const float cy = pt.y - (std::max)(12.0f, symSz * 0.7f);
                if (auto badge = util::createSymbol(sym, pt.x, cy, symSz, symSz, mpCol, &st)) {
                    badge->z = 7;
                    group->add(std::move(badge));
                }

                std::string dispText = !itemValText.empty() ? itemValText : util::formatNumber(py, 0);
                if (!defaultLblFmt.empty()) {
                    dispText = util::formatTemplate(defaultLblFmt, seriesModel.name(), label, dispText);
                }
                auto* lbl = group->addNew<zr::Text>();
                lbl->text = dispText;
                lbl->tx = pt.x; lbl->ty = cy;
                lbl->silent = true; lbl->z = 8;
                lbl->style.fontFamily = ctx.ecModel.fontFamily();
                lbl->style.fontSize = 9.5f;
                lbl->style.textAlign = zr::TextAlign::Center;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                lbl->style.textFill = zr::Color::White;
                lbl->style.hasTextFill = true;
            }
        }
    }

    // 3. markArea (supports category string xAxis/yAxis, coord pairs, itemStyle, and area name labels)
    if (const auto* ma = seriesModel.getRaw("markArea", true); ma && ma->is_object() &&
        ma->contains("data") && (*ma)["data"].is_array()) {
        auto resolveMarkAxis = [](const Axis* ax, const Option& v) -> std::optional<double> {
            if (!ax) return std::nullopt;
            if (v.is_string() && ax->type() == AxisType::Category) {
                const int ord = static_cast<const OrdinalScale*>(ax->scale())->meta()
                    .getOrdinal(v.get_ref<const std::string&>());
                if (ord >= 0) return static_cast<double>(ord);
            }
            return util::tryToNumber(v);
        };
        const Model maModel(*ma);
        const Model maItemStyle = maModel.getModel("itemStyle");
        const zr::Color defaultFill = maItemStyle.getColor("color", true).value_or(util::withAlpha(sColor, 0.14f));
        const float defaultOpacity = maItemStyle.getFloat("opacity", 1.0f, true);
        const Model maLabel = maModel.getModel("label");
        const bool showMaLabel = maLabel.getBool("show", true, true);

        for (const auto& pair : (*ma)["data"]) {
            if (!pair.is_array() || pair.size() < 2 || !pair[0].is_object() || !pair[1].is_object()) continue;
            float x0 = cart.rect.x, x1 = cart.rect.right();
            float y0 = cart.rect.y, y1 = cart.rect.bottom();
            if (pair[0].contains("coord") && pair[0]["coord"].is_array() && pair[0]["coord"].size() >= 2) {
                if (auto nx = resolveMarkAxis(cart.xAxis.get(), pair[0]["coord"][0])) x0 = cart.xAxis->dataToCoord(*nx);
                if (auto ny = resolveMarkAxis(cart.yAxis.get(), pair[0]["coord"][1])) y0 = cart.yAxis->dataToCoord(*ny);
            }
            if (pair[1].contains("coord") && pair[1]["coord"].is_array() && pair[1]["coord"].size() >= 2) {
                if (auto nx = resolveMarkAxis(cart.xAxis.get(), pair[1]["coord"][0])) x1 = cart.xAxis->dataToCoord(*nx);
                if (auto ny = resolveMarkAxis(cart.yAxis.get(), pair[1]["coord"][1])) y1 = cart.yAxis->dataToCoord(*ny);
            }
            if (pair[0].contains("xAxis") && cart.xAxis) {
                if (auto n = resolveMarkAxis(cart.xAxis.get(), pair[0]["xAxis"])) x0 = cart.xAxis->dataToCoord(*n);
            }
            if (pair[1].contains("xAxis") && cart.xAxis) {
                if (auto n = resolveMarkAxis(cart.xAxis.get(), pair[1]["xAxis"])) x1 = cart.xAxis->dataToCoord(*n);
            }
            if (pair[0].contains("yAxis") && cart.yAxis) {
                if (auto n = resolveMarkAxis(cart.yAxis.get(), pair[0]["yAxis"])) y0 = cart.yAxis->dataToCoord(*n);
            }
            if (pair[1].contains("yAxis") && cart.yAxis) {
                if (auto n = resolveMarkAxis(cart.yAxis.get(), pair[1]["yAxis"])) y1 = cart.yAxis->dataToCoord(*n);
            }

            zr::Color areaCol = defaultFill;
            float areaOp = defaultOpacity;
            if (pair[0].contains("itemStyle") && pair[0]["itemStyle"].is_object()) {
                const auto& pis = pair[0]["itemStyle"];
                if (pis.contains("color") && pis["color"].is_string()) {
                    areaCol = util::parseColor(pis["color"].get_ref<const std::string&>()).value_or(areaCol);
                }
                areaOp = pis.value("opacity", areaOp);
            }

            auto* r = group->addNew<zr::Rect>();
            r->rx = (std::min)(x0, x1); r->ry = (std::min)(y0, y1);
            r->width = std::abs(x1 - x0); r->height = std::abs(y1 - y0);
            r->silent = true; r->z = 1;
            r->style.fill = zr::Paint::solid(areaCol);
            r->style.opacity = areaOp;

            const std::string areaName = pair[0].value("name", pair[1].value("name", std::string{}));
            if (showMaLabel && !areaName.empty() && r->width > 8.0f) {
                auto* lbl = group->addNew<zr::Text>();
                lbl->text = areaName;
                lbl->tx = r->rx + r->width * 0.5f;
                lbl->ty = r->ry + 12.0f;
                lbl->silent = true; lbl->z = 7;
                lbl->style.fontFamily = ctx.ecModel.fontFamily();
                lbl->style.fontSize = maLabel.getFloat("fontSize", 10.5f, true);
                lbl->style.textAlign = zr::TextAlign::Center;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                lbl->style.textFill = maLabel.getColor("color", true).value_or(ctx.ecModel.axisLabelColor());
                lbl->style.hasTextFill = true;
            }
        }
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

void renderGraphic(RenderContext& ctx) {
    const auto& graphics = ctx.ecModel.getComponents("graphic");
    if (graphics.empty()) return;

    auto rootGroup = std::make_shared<zr::Group>();
    rootGroup->id = "ec-graphic";
    rootGroup->z = 9;

    auto applyGraphicCommon = [](zr::Displayable& d, const Option& item, const Option& st, int defaultZ) {
        d.z = item.value("z", defaultZ);
        d.silent = item.value("silent", true);
        d.invisible = item.value("invisible", false);
        d.ignore = item.value("ignore", false);
        d.rotation = item.value("rotation", 0.0f);
        d.scaleX = item.value("scaleX", 1.0f);
        d.scaleY = item.value("scaleY", 1.0f);
        if (st.contains("opacity") && st["opacity"].is_number()) d.style.opacity = st["opacity"].get<float>();
        if (st.contains("fill")) d.style.fill = util::parsePaint(st["fill"]);
        if (st.contains("stroke")) {
            d.style.stroke = util::parsePaint(st["stroke"]);
            d.style.lineWidth = st.value("lineWidth", 1.0f);
        }
    };

    std::function<void(const Option&, zr::Group&, float, float)> emitNode =
        [&](const Option& item, zr::Group& parent, float parentW, float parentH) {
        if (!item.is_object()) return;
        if (item.value("$action", std::string{}) == "remove") return;
        const std::string t = item.value("type", std::string{});
        const float lx = item.contains("left")
            ? static_cast<float>(util::parsePercent(item["left"], parentW, 0.0))
            : (item.contains("x") && item["x"].is_number() ? item["x"].get<float>() : 0.0f);
        const float ty = item.contains("top")
            ? static_cast<float>(util::parsePercent(item["top"], parentH, 0.0))
            : (item.contains("y") && item["y"].is_number() ? item["y"].get<float>() : 0.0f);
        const Option st = item.contains("style") && item["style"].is_object() ? item["style"] : Option::object();
        const Option sh = item.contains("shape") && item["shape"].is_object() ? item["shape"] : Option::object();

        if (t == "group") {
            auto sub = std::make_shared<zr::Group>();
            sub->x = lx;
            sub->y = ty;
            sub->rotation = item.value("rotation", 0.0f);
            sub->scaleX = item.value("scaleX", 1.0f);
            sub->scaleY = item.value("scaleY", 1.0f);
            sub->z = item.value("z", 9);
            if (item.contains("children") && item["children"].is_array()) {
                for (const auto& ch : item["children"]) emitNode(ch, *sub, parentW, parentH);
            }
            parent.add(std::move(sub));
        } else if (t == "text") {
            auto* txt = parent.addNew<zr::Text>();
            txt->text = st.value("text", std::string{});
            txt->tx = lx; txt->ty = ty;
            applyGraphicCommon(*txt, item, st, 9);
            txt->style.fontFamily = ctx.ecModel.fontFamily();
            txt->style.fontSize = st.value("fontSize", 13.0f);
            txt->style.textFill = util::parseColor(st.value("fill", std::string{})).value_or(ctx.ecModel.textColor());
            txt->style.hasTextFill = true;
        } else if (t == "rect") {
            auto* r = parent.addNew<zr::Rect>();
            r->rx = lx + sh.value("x", 0.0f); r->ry = ty + sh.value("y", 0.0f);
            r->width = sh.value("width", 0.0f); r->height = sh.value("height", 0.0f);
            r->setRadius(sh.value("r", 0.0f));
            applyGraphicCommon(*r, item, st, 9);
        } else if (t == "circle") {
            auto* c = parent.addNew<zr::Circle>();
            c->cx = lx + sh.value("cx", 0.0f); c->cy = ty + sh.value("cy", 0.0f);
            c->r = sh.value("r", 0.0f);
            applyGraphicCommon(*c, item, st, 9);
        } else if (t == "ring") {
            auto* rg = parent.addNew<zr::Ring>();
            rg->cx = lx + sh.value("cx", 0.0f); rg->cy = ty + sh.value("cy", 0.0f);
            rg->r = sh.value("r", 10.0f); rg->r0 = sh.value("r0", 5.0f);
            applyGraphicCommon(*rg, item, st, 9);
        } else if (t == "sector") {
            auto* sec = parent.addNew<zr::Sector>();
            sec->cx = lx + sh.value("cx", 0.0f); sec->cy = ty + sh.value("cy", 0.0f);
            sec->r = sh.value("r", 20.0f); sec->r0 = sh.value("r0", 0.0f);
            sec->startAngle = sh.value("startAngle", 0.0f);
            sec->endAngle = sh.value("endAngle", kPi);
            sec->clockwise = sh.value("clockwise", true);
            applyGraphicCommon(*sec, item, st, 9);
        } else if (t == "arc") {
            auto* arc = parent.addNew<zr::Arc>();
            arc->cx = lx + sh.value("cx", 0.0f); arc->cy = ty + sh.value("cy", 0.0f);
            arc->r = sh.value("r", 20.0f);
            arc->startAngle = sh.value("startAngle", 0.0f);
            arc->endAngle = sh.value("endAngle", kPi);
            arc->clockwise = sh.value("clockwise", true);
            applyGraphicCommon(*arc, item, st, 9);
        } else if (t == "line") {
            auto* ln = parent.addNew<zr::Line>();
            ln->x1 = lx + sh.value("x1", 0.0f); ln->y1 = ty + sh.value("y1", 0.0f);
            ln->x2 = lx + sh.value("x2", 0.0f); ln->y2 = ty + sh.value("y2", 0.0f);
            applyGraphicCommon(*ln, item, st, 9);
        } else if ((t == "polyline" || t == "polygon") && sh.contains("points") && sh["points"].is_array()) {
            std::vector<zr::Vec2> pts;
            for (const auto& pt : sh["points"]) {
                if (pt.is_array() && pt.size() >= 2) {
                    pts.push_back({lx + pt[0].get<float>(), ty + pt[1].get<float>()});
                }
            }
            if (t == "polyline") {
                auto* pl = parent.addNew<zr::Polyline>();
                pl->points = std::move(pts);
                applyGraphicCommon(*pl, item, st, 9);
            } else {
                auto* pg = parent.addNew<zr::Polygon>();
                pg->points = std::move(pts);
                applyGraphicCommon(*pg, item, st, 9);
            }
        } else if (t == "bezierCurve") {
            auto* bz = parent.addNew<zr::BezierCurve>();
            bz->x1 = lx + sh.value("x1", 0.0f); bz->y1 = ty + sh.value("y1", 0.0f);
            bz->cpx1 = lx + sh.value("cpx1", 0.0f); bz->cpy1 = ty + sh.value("cpy1", 0.0f);
            bz->cpx2 = lx + sh.value("cpx2", bz->cpx1 - lx); bz->cpy2 = ty + sh.value("cpy2", bz->cpy1 - ty);
            bz->x2 = lx + sh.value("x2", 0.0f); bz->y2 = ty + sh.value("y2", 0.0f);
            applyGraphicCommon(*bz, item, st, 9);
        } else if (t == "path" && sh.contains("d") && sh["d"].is_string()) {
            auto* p = parent.addNew<zr::Path>();
            p->d = sh["d"].get<std::string>();
            p->bounds = util::computeSvgPathBounds(p->d);
            p->x = lx; p->y = ty;
            applyGraphicCommon(*p, item, st, 9);
        } else if (t == "image" && st.contains("image")) {
            auto* im = parent.addNew<zr::Image>();
            im->src = st.value("image", std::string{});
            im->ix = lx; im->iy = ty;
            im->width = st.value("width", 48.0f);
            im->height = st.value("height", 48.0f);
            applyGraphicCommon(*im, item, st, 9);
        }
    };

    for (const auto& gm : graphics) {
        if (const auto* elems = gm->getRaw("elements", true); elems && elems->is_array()) {
            for (const auto& el : *elems) emitNode(el, *rootGroup, ctx.width, ctx.height);
        } else {
            emitNode(gm->option(), *rootGroup, ctx.width, ctx.height);
        }
    }

    if (rootGroup->childCount() > 0) ctx.storage.addRoot(rootGroup);
}

void renderTooltip(RenderContext& ctx) {
    if (!ctx.hovered.has_value()) return;
    const auto tipModel = ctx.ecModel.getComponent("tooltip", 0);
    if (tipModel && !tipModel->getBool("show", true, true)) return;

    const auto& h = *ctx.hovered;
    const std::string trigger = tipModel ? tipModel->getString("trigger", "item", true) : "item";
    const zr::Color bgCol = tipModel && tipModel->has("backgroundColor", true)
        ? tipModel->getColor("backgroundColor", true).value_or(zr::Color(0.09f, 0.12f, 0.17f, 0.92f))
        : zr::Color(0.09f, 0.12f, 0.17f, 0.92f);
    const zr::Color borderCol = tipModel && tipModel->has("borderColor", true)
        ? tipModel->getColor("borderColor", true).value_or(ctx.ecModel.getPaletteColor(0))
        : ctx.ecModel.getPaletteColor(0);
    const zr::Color textCol = tipModel && tipModel->has("textStyle", true)
        ? tipModel->getModel("textStyle").getColor("color", true).value_or(zr::Color(0.96f, 0.97f, 0.99f, 1.0f))
        : zr::Color(0.96f, 0.97f, 0.99f, 1.0f);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-tooltip";
    group->z = 100;

    auto splitTooltipLines = [](const std::string& raw) -> std::vector<std::string> {
        std::string norm = raw;
        for (const char* br : {"<br/>", "<br />", "<br>", "<BR/>", "<BR>"}) {
            const std::size_t blen = std::strlen(br);
            for (std::size_t pos = 0; (pos = norm.find(br, pos)) != std::string::npos; ) {
                norm.replace(pos, blen, "\n");
                ++pos;
            }
        }
        std::vector<std::string> out;
        std::size_t start = 0;
        while (start <= norm.size()) {
            const std::size_t nl = norm.find('\n', start);
            if (nl == std::string::npos) {
                out.push_back(norm.substr(start));
                break;
            }
            out.push_back(norm.substr(start, nl - start));
            start = nl + 1;
        }
        return out;
    };

    const std::string customFmt = (tipModel && tipModel->has("formatter", true))
        ? tipModel->getString("formatter", "", true)
        : std::string{};

    if (ctx.formatters && ctx.formatters->tooltip) {
        const std::string cbLabel = ctx.formatters->tooltip(h);
        if (!cbLabel.empty()) {
            const auto lines = splitTooltipLines(cbLabel);
            constexpr float fontSize = 12.0f;
            constexpr float lineH = 18.0f;
            float maxLineW = 64.0f;
            for (const auto& l : lines) {
                maxLineW = (std::max)(maxLineW, static_cast<float>(l.size()) * 6.8f);
            }
            const float pillW = (std::min)(
                (std::max)(80.0f, maxLineW + 16.0f),
                (std::max)(80.0f, ctx.width - 12.0f));
            const float pillH = lines.size() <= 1 ? 24.0f : (10.0f + static_cast<float>(lines.size()) * lineH);
            const float maxX = (std::max)(6.0f, ctx.width - pillW - 6.0f);
            const float maxY = (std::max)(6.0f, ctx.height - pillH - 6.0f);
            const float pillX = std::clamp(h.pointerX + 10.0f, 6.0f, maxX);
            const float pillY = std::clamp(h.pointerY - pillH - 8.0f, 6.0f, maxY);

            auto* bg = group->addNew<zr::Rect>();
            bg->rx = pillX; bg->ry = pillY; bg->width = pillW; bg->height = pillH;
            bg->setRadius(6.0f);
            bg->silent = true; bg->z = 100;
            bg->style.fill = zr::Paint::solid(bgCol);
            bg->style.stroke = zr::Paint::solid(borderCol);
            bg->style.lineWidth = 1.0f;
            for (std::size_t i = 0; i < lines.size(); ++i) {
                auto* txt = group->addNew<zr::Text>();
                txt->text = lines[i];
                txt->tx = pillX + 8.0f;
                txt->ty = lines.size() <= 1 ? (pillY + pillH * 0.5f) : (pillY + 14.0f + static_cast<float>(i) * lineH);
                txt->silent = true; txt->z = 101;
                txt->style.fontFamily = ctx.ecModel.fontFamily();
                txt->style.fontSize = fontSize;
                txt->style.textAlign = zr::TextAlign::Left;
                txt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                txt->style.textFill = textCol;
                txt->style.hasTextFill = true;
            }
            ctx.storage.addRoot(group);
            return;
        }
    }

    // Multi-series axis tooltip card when trigger == "axis" and dataIndex is valid
    if (trigger == "axis" && h.dataIndex >= 0 && !ctx.ecModel.series().empty()) {
        struct TipRow {
            zr::Color dot;
            std::string seriesName;
            std::string valStr;
            std::string text;
        };
        std::vector<TipRow> rows;
        std::string header = !h.name.empty() ? h.name : h.id;
        for (const auto& s : ctx.ecModel.series()) {
            if (!s->visible || s->coordinateSystem() != "cartesian2d") continue;
            if (static_cast<std::size_t>(h.dataIndex) >= s->data().count()) continue;
            const auto& item = s->data().item(static_cast<std::size_t>(h.dataIndex));
            if (item.filteredOut) continue;
            if (header.empty()) header = item.name;
            const auto& st = s->subType();
            if ((st == "candlestick" || st == "k" || st == "ohlc") && item.values.size() >= 4) {
                const std::size_t off = item.values.size() >= 5 ? 1 : 0;
                const double op = item.values[off + 0], cl = item.values[off + 1];
                const double lo = item.values[off + 2], hi = item.values[off + 3];
                const zr::Color cDot = cl >= op
                    ? s->getModel("itemStyle").getColor("color", true).value_or(util::parseColor("#eb5454").value())
                    : s->getModel("itemStyle").getColor("color0", true).value_or(util::parseColor("#47b262").value());
                const std::string ohlcStr = "O:" + util::formatNumber(op, 2) +
                    " C:" + util::formatNumber(cl, 2) +
                    " L:" + util::formatNumber(lo, 2) +
                    " H:" + util::formatNumber(hi, 2);
                rows.push_back({cDot, s->name(), ohlcStr, s->name() + " " + ohlcStr});
            } else {
                const double v = item.values.size() >= 2 ? item.values[1] : item.primaryValue();
                if (!std::isfinite(v)) continue;
                const std::string vs = util::formatNumber(v, 2);
                rows.push_back({item.visualColor.value_or(s->data().seriesColor),
                                s->name(), vs, s->name() + ": " + vs});
            }
        }
        if (!rows.empty()) {
            if (!customFmt.empty()) {
                // Support {b}, {a0}, {c0}, {a1}, {c1}, ... in axis formatter
                std::string formatted = customFmt;
                auto repAll = [&](const std::string& tok, const std::string& val) {
                    for (std::size_t pos = 0; (pos = formatted.find(tok, pos)) != std::string::npos; ) {
                        formatted.replace(pos, tok.size(), val);
                        pos += val.size();
                    }
                };
                repAll("{b}", header);
                repAll("{b0}", header);
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    repAll("{a" + std::to_string(i) + "}", rows[i].seriesName);
                    repAll("{c" + std::to_string(i) + "}", rows[i].valStr);
                }
                repAll("{a}", rows[0].seriesName);
                repAll("{c}", rows[0].valStr);
                const auto lines = splitTooltipLines(formatted);
                constexpr float fontSize = 11.5f;
                constexpr float rowH = 18.0f;
                float maxW = 80.0f;
                for (const auto& l : lines) maxW = (std::max)(maxW, static_cast<float>(l.size()) * 6.6f + 16.0f);
                const float cardW = std::clamp(maxW, 90.0f, (std::max)(90.0f, ctx.width - 12.0f));
                const float cardH = 12.0f + static_cast<float>(lines.size()) * rowH;
                const float cardX = std::clamp(h.pointerX + 12.0f, 6.0f, (std::max)(6.0f, ctx.width - cardW - 6.0f));
                const float cardY = std::clamp(h.pointerY - cardH - 8.0f, 6.0f, (std::max)(6.0f, ctx.height - cardH - 6.0f));

                auto* bg = group->addNew<zr::Rect>();
                bg->rx = cardX; bg->ry = cardY; bg->width = cardW; bg->height = cardH;
                bg->setRadius(6.0f); bg->silent = true; bg->z = 100;
                bg->style.fill = zr::Paint::solid(bgCol);
                bg->style.stroke = zr::Paint::solid(borderCol);
                bg->style.lineWidth = 1.0f;
                bg->style.shadowBlur = 8.0f;
                bg->style.shadowOffsetY = 2.0f;
                bg->style.shadowColor = zr::Color(0.0f, 0.0f, 0.0f, 0.25f);

                for (std::size_t i = 0; i < lines.size(); ++i) {
                    auto* rt = group->addNew<zr::Text>();
                    rt->text = lines[i];
                    rt->tx = cardX + 8.0f; rt->ty = cardY + 6.0f + static_cast<float>(i) * rowH;
                    rt->silent = true; rt->z = 101;
                    rt->style.fontFamily = ctx.ecModel.fontFamily();
                    rt->style.fontSize = fontSize;
                    rt->style.fontBold = (i == 0 && lines.size() > 1);
                    rt->style.textFill = textCol; rt->style.hasTextFill = true;
                }
                ctx.storage.addRoot(group);
                return;
            }
            constexpr float fontSize = 11.5f;
            constexpr float rowH = 18.0f;
            float maxLineW = static_cast<float>(header.size()) * 6.8f;
            for (const auto& r : rows) {
                maxLineW = (std::max)(maxLineW, static_cast<float>(r.text.size()) * 6.5f + 16.0f);
            }
            const float cardW = std::clamp(maxLineW + 20.0f, 110.0f, (std::max)(110.0f, ctx.width - 12.0f));
            const float cardH = 24.0f + static_cast<float>(rows.size()) * rowH + 6.0f;
            const float cardX = std::clamp(h.pointerX + 12.0f, 6.0f, (std::max)(6.0f, ctx.width - cardW - 6.0f));
            const float cardY = std::clamp(h.pointerY - cardH - 8.0f, 6.0f, (std::max)(6.0f, ctx.height - cardH - 6.0f));

            auto* bg = group->addNew<zr::Rect>();
            bg->rx = cardX; bg->ry = cardY; bg->width = cardW; bg->height = cardH;
            bg->setRadius(6.0f); bg->silent = true; bg->z = 100;
            bg->style.fill = zr::Paint::solid(bgCol);
            bg->style.stroke = zr::Paint::solid(borderCol);
            bg->style.lineWidth = 1.0f;
            bg->style.shadowBlur = 8.0f;
            bg->style.shadowOffsetY = 2.0f;
            bg->style.shadowColor = zr::Color(0.0f, 0.0f, 0.0f, 0.25f);

            auto* hdr = group->addNew<zr::Text>();
            hdr->text = header;
            hdr->tx = cardX + 10.0f; hdr->ty = cardY + 6.0f;
            hdr->silent = true; hdr->z = 101;
            hdr->style.fontFamily = ctx.ecModel.fontFamily();
            hdr->style.fontSize = fontSize; hdr->style.fontBold = true;
            hdr->style.textFill = textCol; hdr->style.hasTextFill = true;

            for (std::size_t i = 0; i < rows.size(); ++i) {
                const float ry = cardY + 26.0f + static_cast<float>(i) * rowH;
                auto* dot = group->addNew<zr::Circle>();
                dot->cx = cardX + 14.0f; dot->cy = ry + 6.0f; dot->r = 3.5f;
                dot->silent = true; dot->z = 101;
                dot->style.fill = zr::Paint::solid(rows[i].dot);

                auto* rt = group->addNew<zr::Text>();
                rt->text = rows[i].text;
                rt->tx = cardX + 23.0f; rt->ty = ry;
                rt->silent = true; rt->z = 101;
                rt->style.fontFamily = ctx.ecModel.fontFamily();
                rt->style.fontSize = fontSize;
                rt->style.textFill = textCol; rt->style.hasTextFill = true;
            }
            ctx.storage.addRoot(group);
            return;
        }
    }

    std::string label = h.id.empty() ? h.name : h.id;
    if (auto s = ctx.ecModel.getSeriesByIndex(h.seriesIndex);
        s && (s->subType() == "candlestick" || s->subType() == "k" || s->subType() == "ohlc") &&
        h.dataIndex >= 0 && static_cast<std::size_t>(h.dataIndex) < s->data().count() && customFmt.empty()) {
        const auto& item = s->data().item(static_cast<std::size_t>(h.dataIndex));
        if (item.values.size() >= 4) {
            const std::size_t off = item.values.size() >= 5 ? 1 : 0;
            label += "\nOpen: " + util::formatNumber(item.values[off + 0], 2) +
                     "\nClose: " + util::formatNumber(item.values[off + 1], 2) +
                     "\nLow: " + util::formatNumber(item.values[off + 2], 2) +
                     "\nHigh: " + util::formatNumber(item.values[off + 3], 2);
        } else {
            label += ": " + util::formatNumber(h.value, 2);
        }
    } else {
        if (!h.seriesName.empty() && h.seriesName != label && h.seriesName.rfind("series", 0) != 0) {
            label += " (" + h.seriesName + ")";
        }
        label += ": " + util::formatNumber(h.value, 2);
    }

    if (!customFmt.empty()) {
        // Compute {d} percent for pie/funnel series automatically
        std::string pctStr;
        if (auto s = ctx.ecModel.getSeriesByIndex(h.seriesIndex); s && (s->subType() == "pie" || s->subType() == "funnel")) {
            double total = 0.0;
            for (const auto& it : s->data().items()) {
                if (!it.filteredOut && std::isfinite(it.primaryValue()) && it.primaryValue() > 0.0) {
                    total += it.primaryValue();
                }
            }
            if (total > 0.0 && std::isfinite(h.value)) {
                pctStr = util::formatNumber(h.value / total * 100.0, 1);
            }
        }
        const std::string sTitle = (h.seriesIndex >= 0 && ctx.ecModel.getSeriesByIndex(h.seriesIndex))
            ? ctx.ecModel.getSeriesByIndex(h.seriesIndex)->name()
            : h.seriesName;
        label = util::formatTemplate(customFmt, sTitle, h.name.empty() ? h.id : h.name,
                                     util::formatNumber(h.value, 2), pctStr);
    }

    const auto lines = splitTooltipLines(label);
    constexpr float fontSize = 12.0f;
    constexpr float lineH = 18.0f;
    float maxLineW = 64.0f;
    for (const auto& l : lines) {
        maxLineW = (std::max)(maxLineW, static_cast<float>(l.size()) * 6.8f);
    }
    const float pillW = (std::min)(
        (std::max)(80.0f, maxLineW + 16.0f),
        (std::max)(80.0f, ctx.width - 12.0f));
    const float pillH = lines.size() <= 1 ? 24.0f : (10.0f + static_cast<float>(lines.size()) * lineH);
    const float maxX = (std::max)(6.0f, ctx.width - pillW - 6.0f);
    const float maxY = (std::max)(6.0f, ctx.height - pillH - 6.0f);
    const float pillX = std::clamp(h.pointerX + 10.0f, 6.0f, maxX);
    const float pillY = std::clamp(h.pointerY - pillH - 8.0f, 6.0f, maxY);

    auto* bg = group->addNew<zr::Rect>();
    bg->rx = pillX; bg->ry = pillY; bg->width = pillW; bg->height = pillH;
    bg->setRadius(6.0f);
    bg->silent = true; bg->z = 100;
    bg->style.fill = zr::Paint::solid(bgCol);
    bg->style.stroke = zr::Paint::solid(borderCol);
    bg->style.lineWidth = 1.0f;
    bg->style.shadowBlur = 8.0f;
    bg->style.shadowOffsetY = 2.0f;
    bg->style.shadowColor = zr::Color(0.0f, 0.0f, 0.0f, 0.25f);

    for (std::size_t i = 0; i < lines.size(); ++i) {
        auto* txt = group->addNew<zr::Text>();
        txt->text = lines[i];
        txt->tx = pillX + 8.0f;
        txt->ty = lines.size() <= 1
            ? (pillY + (pillH - fontSize) * 0.5f)
            : (pillY + 6.0f + static_cast<float>(i) * lineH);
        txt->silent = true; txt->z = 101;
        txt->style.fontFamily = ctx.ecModel.fontFamily();
        txt->style.fontSize = fontSize;
        txt->style.fontBold = (i == 0 && lines.size() > 1);
        txt->style.textAlign = zr::TextAlign::Left;
        txt->style.textVerticalAlign = zr::TextVerticalAlign::Top;
        txt->style.textFill = textCol;
        txt->style.hasTextFill = true;
    }

    ctx.storage.addRoot(group);
}

} // namespace gChart::component
