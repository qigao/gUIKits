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


void renderScatter(const SeriesModel& seriesModel, RenderContext& ctx, bool isEffect) {
    const std::string cs = seriesModel.coordinateSystem();
    const auto cartOpt = (cs == "cartesian2d") ? ctx.coordMgr.getCartesian(seriesModel.xAxisIndex(), seriesModel.yAxisIndex()) : std::nullopt;
    const auto* geo = cs == "geo" ? ctx.coordMgr.getGeo(seriesModel.geoIndex()) : nullptr;
    if (geo && geo->regions.empty()) return;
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
    const bool avoidMarkers = geo && showLabel && seriesModel.getModel("labelLayout").getBool("hideOverlap",false,true);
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
        } else if (geo && item.scalarDimension >= 0) {
            datumVal = item.dimValue(static_cast<std::size_t>(item.scalarDimension));
            if (!std::isfinite(datumVal)) continue;
            const auto center = geo->regionToPoint(item.name);
            if (!center) continue;
            pt = *center;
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
                const auto before = group->childCount();
                util::emitRichOrPlainText(*group, txt, pt.x, pt.y - szH * 0.5f - 6.0f,
                                          ls, seriesModel.z() + 2, labelModel.getRaw("rich", true), true);
                if (avoidMarkers && group->childCount() == before + 1 &&
                    group->children().back()->type() == zr::ElementType::Text) {
                    auto& label = static_cast<zr::Text&>(*group->children().back());
                    const float w = isEffect ? 1.8f * szW : szW;
                    const float h = isEffect ? (std::max)(w, szH) : szH;
                    label.labelAnchor = zr::BoundingRect{pt.x - w/2, pt.y - h/2, w, h};
                }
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
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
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
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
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
        // Grow the body, wicks and OHLC hit area together from the opening price.
        const auto fromOpen = [&](double price) {
            const float target = valAx.dataToCoord(price);
            return ctx.animProgress == 1.0f ? target : vOpen + (target - vOpen) * ctx.animProgress;
        };
        const float vClose = fromOpen(close);
        const float vLow = fromOpen(low);
        const float vHigh = fromOpen(high);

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
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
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
