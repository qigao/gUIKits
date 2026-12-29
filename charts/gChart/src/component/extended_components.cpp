#include "gChart/component/components.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/layout.h"
#include "gChart/util/number.h"
#include "gChart/util/symbol.h"
#include "gChart/zrender/shapes.h"

#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace gChart::component {

namespace {

std::string jsonLabel(const Option& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) return util::formatNumber(v.get<double>(), 2);
    if (v.is_object() && v.contains("value")) return jsonLabel(v["value"]);
    return {};
}

} // namespace

// ============================================================================
// 1. SingleAxis View (echarts/src/component/axis/SingleAxisView.ts)
// ============================================================================
void renderSingleAxes(RenderContext& ctx) {
    const auto& axes = ctx.coordMgr.singleAxes();
    if (axes.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-single-axis";
    group->z = 1;

    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    const zr::Color lblCol = ctx.ecModel.axisLabelColor();

    for (const auto& sc : axes) {
        if (!sc.axis || !sc.model || !sc.model->getBool("show", true, true)) continue;
        const bool vertical = (sc.orient == "vertical");
        const float axisPos = vertical ? sc.rect.x : sc.rect.bottom();

        auto* ln = group->addNew<zr::Line>();
        if (vertical) {
            ln->x1 = axisPos; ln->y1 = sc.rect.y;
            ln->x2 = axisPos; ln->y2 = sc.rect.bottom();
        } else {
            ln->x1 = sc.rect.x; ln->y1 = axisPos;
            ln->x2 = sc.rect.right(); ln->y2 = axisPos;
        }
        ln->silent = true; ln->z = 1;
        ln->style.stroke = zr::Paint::solid(axisCol);
        ln->style.lineWidth = 1.0f;

        const auto ticks = sc.axis->getTicksCoords();
        const std::size_t stride = ticks.size() > 1
            ? static_cast<std::size_t>((std::max)(1.0, std::ceil(static_cast<double>(ticks.size()) /
                (std::max)(2.0, static_cast<double>(vertical ? sc.rect.height : sc.rect.width) / 56.0))))
            : 1;

        for (std::size_t i = 0; i < ticks.size(); ++i) {
            const auto& tk = ticks[i];
            auto* tick = group->addNew<zr::Line>();
            if (vertical) {
                tick->x1 = axisPos - 4.0f; tick->y1 = tk.coord;
                tick->x2 = axisPos; tick->y2 = tk.coord;
            } else {
                tick->x1 = tk.coord; tick->y1 = axisPos;
                tick->x2 = tk.coord; tick->y2 = axisPos + 4.0f;
            }
            tick->silent = true; tick->z = 1;
            tick->style.stroke = zr::Paint::solid(axisCol);
            tick->style.lineWidth = 1.0f;

            if (i % stride == 0) {
                auto* t = group->addNew<zr::Text>();
                t->text = tk.label;
                t->tx = vertical ? (axisPos - 8.0f) : tk.coord;
                t->ty = vertical ? tk.coord : (axisPos + 8.0f);
                t->silent = true; t->z = 2;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = 11.0f;
                t->style.textAlign = vertical ? zr::TextAlign::Right : zr::TextAlign::Center;
                t->style.textVerticalAlign = vertical ? zr::TextVerticalAlign::Middle : zr::TextVerticalAlign::Top;
                t->style.textFill = lblCol;
                t->style.hasTextFill = true;
            }
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 2. Parallel Coordinate Axes View (echarts/src/component/axis/ParallelAxisView.ts)
// ============================================================================
void renderParallelAxes(RenderContext& ctx) {
    const auto& parallels = ctx.coordMgr.parallels();
    if (parallels.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-parallel-axes";
    group->z = 1;

    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    const zr::Color lblCol = ctx.ecModel.axisLabelColor();

    for (const auto& pc : parallels) {
        const bool isVert = (pc.layout == "vertical");
        for (const auto& pa : pc.axes) {
            if (!pa.axis) continue;

            auto* ln = group->addNew<zr::Line>();
            if (isVert) {
                ln->x1 = pc.rect.x; ln->y1 = pa.pos;
                ln->x2 = pc.rect.right(); ln->y2 = pa.pos;
            } else {
                ln->x1 = pa.pos; ln->y1 = pc.rect.y;
                ln->x2 = pa.pos; ln->y2 = pc.rect.bottom();
            }
            ln->silent = true; ln->z = 1;
            ln->style.stroke = zr::Paint::solid(axisCol);
            ln->style.lineWidth = 1.2f;

            // Axis title
            if (!pa.name.empty()) {
                auto* nt = group->addNew<zr::Text>();
                nt->text = pa.name;
                nt->tx = isVert ? (pc.rect.x - 10.0f) : pa.pos;
                nt->ty = isVert ? pa.pos : (pc.rect.y - 12.0f);
                nt->silent = true; nt->z = 2;
                nt->style.fontFamily = ctx.ecModel.fontFamily();
                nt->style.fontSize = 11.5f;
                nt->style.fontBold = true;
                nt->style.textAlign = isVert ? zr::TextAlign::Right : zr::TextAlign::Center;
                nt->style.textVerticalAlign = isVert ? zr::TextVerticalAlign::Middle : zr::TextVerticalAlign::Bottom;
                nt->style.textFill = ctx.ecModel.textColor();
                nt->style.hasTextFill = true;
            }

            // Ticks & labels
            const auto ticks = pa.axis->getTicksCoords();
            for (const auto& tk : ticks) {
                auto* tick = group->addNew<zr::Line>();
                if (isVert) {
                    tick->x1 = tk.coord; tick->y1 = pa.pos;
                    tick->x2 = tk.coord; tick->y2 = pa.pos + 4.0f;
                } else {
                    tick->x1 = pa.pos - 4.0f; tick->y1 = tk.coord;
                    tick->x2 = pa.pos; tick->y2 = tk.coord;
                }
                tick->silent = true; tick->z = 1;
                tick->style.stroke = zr::Paint::solid(axisCol);
                tick->style.lineWidth = 1.0f;

                auto* lbl = group->addNew<zr::Text>();
                lbl->text = tk.label;
                lbl->tx = isVert ? tk.coord : (pa.pos - 7.0f);
                lbl->ty = isVert ? (pa.pos + 7.0f) : tk.coord;
                lbl->silent = true; lbl->z = 2;
                lbl->style.fontFamily = ctx.ecModel.fontFamily();
                lbl->style.fontSize = 10.0f;
                lbl->style.textAlign = isVert ? zr::TextAlign::Center : zr::TextAlign::Right;
                lbl->style.textVerticalAlign = isVert ? zr::TextVerticalAlign::Top : zr::TextVerticalAlign::Middle;
                lbl->style.textFill = lblCol;
                lbl->style.hasTextFill = true;
            }
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 3. Calendar Coordinate View (echarts/src/component/calendar/CalendarView.ts)
// ============================================================================
void renderCalendars(RenderContext& ctx) {
    const auto& cals = ctx.coordMgr.calendars();
    if (cals.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-calendar";
    group->z = 0;

    static const char* kMonthNames[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    static const char* kDayNames[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

    for (const auto& cal : cals) {
        if (!cal.model) continue;
        const auto itemStyle = cal.model->getModel("itemStyle");
        const zr::Color cellFill = itemStyle.getColor("color", true)
            .value_or(ctx.ecModel.isDarkMode() ? zr::Color(0.16f, 0.17f, 0.20f, 1.0f)
                                               : zr::Color(0.97f, 0.98f, 0.99f, 1.0f));
        const zr::Color borderCol = itemStyle.getColor("borderColor", true)
            .value_or(ctx.ecModel.splitLineColor());
        const float borderW = itemStyle.getFloat("borderWidth", 0.8f, true);

        // Render day cells
        int prevMonth = -1;
        for (int day = cal.startEpochDay; day <= cal.endEpochDay; ++day) {
            auto rOpt = cal.dateToCell(day);
            if (!rOpt) continue;
            auto* cell = group->addNew<zr::Rect>();
            cell->rx = rOpt->x;
            cell->ry = rOpt->y;
            cell->width = rOpt->width;
            cell->height = rOpt->height;
            cell->silent = true;
            cell->z = 0;
            cell->style.fill = zr::Paint::solid(cellFill);
            cell->style.stroke = zr::Paint::solid(borderCol);
            cell->style.lineWidth = borderW;

            int y = 0, m = 0, d = 0, wd = 0;
            CalendarCoord::epochDayToYmd(day, y, m, d, wd);
            if (m != prevMonth && m >= 1 && m <= 12) {
                prevMonth = m;
                const auto mlModel = cal.model->getModel("monthLabel");
                if (mlModel.getBool("show", true, true)) {
                    auto* ml = group->addNew<zr::Text>();
                    ml->text = kMonthNames[m - 1];
                    ml->tx = cal.orient == "vertical" ? (cal.rect.x - 8.0f) : (rOpt->x + 4.0f);
                    ml->ty = cal.orient == "vertical" ? (rOpt->y + rOpt->height * 0.5f) : (cal.rect.y - 8.0f);
                    ml->silent = true; ml->z = 2;
                    ml->style.fontFamily = ctx.ecModel.fontFamily();
                    ml->style.fontSize = mlModel.getFloat("fontSize", 10.5f, true);
                    ml->style.textAlign = cal.orient == "vertical" ? zr::TextAlign::Right : zr::TextAlign::Left;
                    ml->style.textVerticalAlign = cal.orient == "vertical" ? zr::TextVerticalAlign::Middle : zr::TextVerticalAlign::Bottom;
                    ml->style.textFill = ctx.ecModel.axisLabelColor();
                    ml->style.hasTextFill = true;
                }
            }
        }

        // Day labels (Sun..Sat)
        const auto dlModel = cal.model->getModel("dayLabel");
        if (dlModel.getBool("show", true, true)) {
            for (int wd = 0; wd < 7; ++wd) {
                auto* dl = group->addNew<zr::Text>();
                dl->text = kDayNames[wd];
                dl->tx = cal.orient == "vertical"
                    ? (cal.rect.x + (static_cast<float>(wd) + 0.5f) * cal.cellWidth)
                    : (cal.rect.x - 8.0f);
                dl->ty = cal.orient == "vertical"
                    ? (cal.rect.y - 8.0f)
                    : (cal.rect.y + (static_cast<float>(wd) + 0.5f) * cal.cellHeight);
                dl->silent = true; dl->z = 2;
                dl->style.fontFamily = ctx.ecModel.fontFamily();
                dl->style.fontSize = dlModel.getFloat("fontSize", 10.0f, true);
                dl->style.textAlign = cal.orient == "vertical" ? zr::TextAlign::Center : zr::TextAlign::Right;
                dl->style.textVerticalAlign = cal.orient == "vertical" ? zr::TextVerticalAlign::Bottom : zr::TextVerticalAlign::Middle;
                dl->style.textFill = ctx.ecModel.axisLabelColor();
                dl->style.hasTextFill = true;
            }
        }

        // Year label
        const auto ylModel = cal.model->getModel("yearLabel");
        if (ylModel.getBool("show", true, true)) {
            auto* yl = group->addNew<zr::Text>();
            yl->text = std::to_string(cal.startYear);
            yl->tx = cal.orient == "vertical" ? cal.rect.cx() : (cal.rect.x - 32.0f);
            yl->ty = cal.orient == "vertical" ? (cal.rect.y - 24.0f) : cal.rect.cy();
            yl->silent = true; yl->z = 2;
            yl->style.fontFamily = ctx.ecModel.fontFamily();
            yl->style.fontSize = ylModel.getFloat("fontSize", 13.0f, true);
            yl->style.fontBold = true;
            yl->style.textAlign = zr::TextAlign::Center;
            yl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            yl->style.textFill = ctx.ecModel.axisLabelColor();
            yl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 4. Matrix Coordinate View (ECharts 6.1.0 — echarts/src/component/matrix)
// ============================================================================
void renderMatrices(RenderContext& ctx) {
    const auto& mats = ctx.coordMgr.matrices();
    if (mats.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-matrix";
    group->z = 0;

    const zr::Color borderCol = ctx.ecModel.splitLineColor();
    const zr::Color headerBg = ctx.ecModel.isDarkMode()
        ? zr::Color(0.18f, 0.20f, 0.24f, 1.0f)
        : zr::Color(0.95f, 0.96f, 0.98f, 1.0f);
    const zr::Color bodyBg = ctx.ecModel.isDarkMode()
        ? zr::Color(0.12f, 0.13f, 0.16f, 1.0f)
        : zr::Color::White;

    for (const auto& mc : mats) {
        // Outer border & corner
        if (mc.cornerRect.width > 0.0f && mc.cornerRect.height > 0.0f) {
            auto* corner = group->addNew<zr::Rect>();
            corner->rx = mc.cornerRect.x; corner->ry = mc.cornerRect.y;
            corner->width = mc.cornerRect.width; corner->height = mc.cornerRect.height;
            corner->silent = true; corner->z = 0;
            corner->style.fill = zr::Paint::solid(headerBg);
            corner->style.stroke = zr::Paint::solid(borderCol);
            corner->style.lineWidth = 1.0f;
        }

        // X header cells
        for (const auto& hc : mc.xHeaders) {
            auto* r = group->addNew<zr::Rect>();
            r->rx = hc.rect.x; r->ry = hc.rect.y;
            r->width = hc.rect.width; r->height = hc.rect.height;
            r->silent = true; r->z = 0;
            r->style.fill = zr::Paint::solid(headerBg);
            r->style.stroke = zr::Paint::solid(borderCol);
            r->style.lineWidth = 1.0f;

            if (!hc.value.empty()) {
                auto* t = group->addNew<zr::Text>();
                t->text = hc.value;
                t->tx = hc.rect.cx(); t->ty = hc.rect.cy();
                t->silent = true; t->z = 1;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = 11.0f;
                t->style.fontBold = hc.leafSpan > 1;
                t->style.textAlign = zr::TextAlign::Center;
                t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                t->style.textFill = ctx.ecModel.textColor();
                t->style.hasTextFill = true;
            }
        }

        // Y header cells
        for (const auto& hc : mc.yHeaders) {
            auto* r = group->addNew<zr::Rect>();
            r->rx = hc.rect.x; r->ry = hc.rect.y;
            r->width = hc.rect.width; r->height = hc.rect.height;
            r->silent = true; r->z = 0;
            r->style.fill = zr::Paint::solid(headerBg);
            r->style.stroke = zr::Paint::solid(borderCol);
            r->style.lineWidth = 1.0f;

            if (!hc.value.empty()) {
                auto* t = group->addNew<zr::Text>();
                t->text = hc.value;
                t->tx = hc.rect.cx(); t->ty = hc.rect.cy();
                t->silent = true; t->z = 1;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = 11.0f;
                t->style.fontBold = hc.leafSpan > 1;
                t->style.textAlign = zr::TextAlign::Center;
                t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                t->style.textFill = ctx.ecModel.textColor();
                t->style.hasTextFill = true;
            }
        }

        // Body cells grid
        for (int r = 0; r < mc.rowCount; ++r) {
            for (int c = 0; c < mc.colCount; ++c) {
                auto* cell = group->addNew<zr::Rect>();
                cell->rx = mc.colX[static_cast<std::size_t>(c)];
                cell->ry = mc.rowY[static_cast<std::size_t>(r)];
                cell->width = mc.colX[static_cast<std::size_t>(c + 1)] - cell->rx;
                cell->height = mc.rowY[static_cast<std::size_t>(r + 1)] - cell->ry;
                cell->silent = true; cell->z = 0;
                cell->style.fill = zr::Paint::solid(bodyBg);
                cell->style.stroke = zr::Paint::solid(borderCol);
                cell->style.lineWidth = 0.8f;
            }
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 5. Axis Break Zigzag Indicator (ECharts 6.1.0 — axis.breaks)
// ============================================================================
void renderAxisBreaks(RenderContext& ctx) {
    const auto& grids = ctx.coordMgr.grids();
    if (grids.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-axis-breaks";
    group->z = 5;

    const zr::Color zigCol = ctx.ecModel.axisLineColor();
    const zr::Color bgCol = ctx.ecModel.backgroundColor().value_or(
        ctx.ecModel.isDarkMode() ? zr::Color(0.09f, 0.10f, 0.12f, 1.0f) : zr::Color::White);

    auto drawZigzagY = [&](const Axis& ax, const zr::BoundingRect& rect) {
        if (!ax.scale() || !ax.scale()->hasBreaks()) return;
        for (const auto& brk : ax.scale()->breaks()) {
            if (brk.isExpanded) continue;
            const float y0 = ax.dataToCoord(brk.start);
            const float y1 = ax.dataToCoord(brk.end);
            const float yTop = (std::min)(y0, y1);
            const float yBot = (std::max)(y0, y1);
            const float bandH = (std::max)(6.0f, yBot - yTop);
            const float yMid = (yTop + yBot) * 0.5f;

            // Translucent break strip across grid
            auto* strip = group->addNew<zr::Rect>();
            strip->rx = rect.x; strip->ry = yMid - bandH * 0.45f;
            strip->width = rect.width; strip->height = bandH * 0.9f;
            strip->silent = true; strip->z = 5;
            strip->style.fill = zr::Paint::solid(util::withAlpha(bgCol, 0.85f));

            // Zigzag wave lines on top & bottom edges of break gap
            for (float edgeY : {yMid - bandH * 0.35f, yMid + bandH * 0.35f}) {
                auto* zig = group->addNew<zr::Polyline>();
                const int steps = (std::max)(6, static_cast<int>(rect.width / 16.0f));
                for (int s = 0; s <= steps; ++s) {
                    const float px = rect.x + rect.width * static_cast<float>(s) / static_cast<float>(steps);
                    const float py = edgeY + ((s % 2 == 0) ? -2.5f : 2.5f);
                    zig->points.push_back({px, py});
                }
                zig->silent = true; zig->z = 6;
                zig->style.stroke = zr::Paint::solid(util::withAlpha(zigCol, 0.65f));
                zig->style.lineWidth = 1.1f;
            }
        }
    };

    auto drawZigzagX = [&](const Axis& ax, const zr::BoundingRect& rect) {
        if (!ax.scale() || !ax.scale()->hasBreaks()) return;
        for (const auto& brk : ax.scale()->breaks()) {
            if (brk.isExpanded) continue;
            const float x0 = ax.dataToCoord(brk.start);
            const float x1 = ax.dataToCoord(brk.end);
            const float xL = (std::min)(x0, x1);
            const float xR = (std::max)(x0, x1);
            const float bandW = (std::max)(6.0f, xR - xL);
            const float xMid = (xL + xR) * 0.5f;

            auto* strip = group->addNew<zr::Rect>();
            strip->rx = xMid - bandW * 0.45f; strip->ry = rect.y;
            strip->width = bandW * 0.9f; strip->height = rect.height;
            strip->silent = true; strip->z = 5;
            strip->style.fill = zr::Paint::solid(util::withAlpha(bgCol, 0.85f));

            for (float edgeX : {xMid - bandW * 0.35f, xMid + bandW * 0.35f}) {
                auto* zig = group->addNew<zr::Polyline>();
                const int steps = (std::max)(6, static_cast<int>(rect.height / 16.0f));
                for (int s = 0; s <= steps; ++s) {
                    const float py = rect.y + rect.height * static_cast<float>(s) / static_cast<float>(steps);
                    const float px = edgeX + ((s % 2 == 0) ? -2.5f : 2.5f);
                    zig->points.push_back({px, py});
                }
                zig->silent = true; zig->z = 6;
                zig->style.stroke = zr::Paint::solid(util::withAlpha(zigCol, 0.65f));
                zig->style.lineWidth = 1.1f;
            }
        }
    };

    for (const auto& ax : ctx.coordMgr.yAxes()) {
        if (ax && ax->gridIndex >= 0 && static_cast<std::size_t>(ax->gridIndex) < grids.size()) {
            drawZigzagY(*ax, grids[static_cast<std::size_t>(ax->gridIndex)].rect);
        }
    }
    for (const auto& ax : ctx.coordMgr.xAxes()) {
        if (ax && ax->gridIndex >= 0 && static_cast<std::size_t>(ax->gridIndex) < grids.size()) {
            drawZigzagX(*ax, grids[static_cast<std::size_t>(ax->gridIndex)].rect);
        }
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

// ============================================================================
// 6. AxisPointer View (echarts/src/component/axisPointer)
// ============================================================================
void renderAxisPointer(RenderContext& ctx) {
    if (!ctx.hovered) return;

    // Check global `axisPointer` or `tooltip.axisPointer`
    std::string apType = "none";
    bool showLabel = false;
    zr::Color lineCol = util::withAlpha(ctx.ecModel.axisLineColor(), 0.7f);

    if (auto ap = ctx.ecModel.getComponent("axisPointer", 0)) {
        if (ap->getBool("show", true, true)) {
            apType = ap->getString("type", "line", true);
            showLabel = ap->getModel("label").getBool("show", true, true);
        }
    }
    if (auto tip = ctx.ecModel.getComponent("tooltip", 0)) {
        if (tip->has("axisPointer", true)) {
            const auto tap = tip->getModel("axisPointer");
            const std::string t = tap.getString("type", "", true);
            if (!t.empty()) apType = t;
            if (tap.has("label", true)) showLabel = tap.getModel("label").getBool("show", true, true);
        } else if (tip->getString("trigger", "item", true) == "axis" && apType == "none") {
            apType = "line";
        }
    }
    if (apType == "none") return;

    const float px = ctx.hovered->pointerX;
    const float py = ctx.hovered->pointerY;

    bool linkAllX = false;
    if (auto ap = ctx.ecModel.getComponent("axisPointer", 0)) {
        if (const auto* lnk = ap->getRaw("link", true)) {
            if (lnk->is_array() && !lnk->empty()) linkAllX = true;
            else if (lnk->is_object() && lnk->contains("xAxisIndex")) linkAllX = true;
        }
    }

    bool anyGridContains = false;
    for (const auto& grid : ctx.coordMgr.grids()) {
        if (grid.rect.contain(px, py)) { anyGridContains = true; break; }
    }
    if (!anyGridContains) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-axis-pointer";
    group->z = 14;

    for (const auto& grid : ctx.coordMgr.grids()) {
        const bool isActiveGrid = grid.rect.contain(px, py);
        if (!isActiveGrid && !(linkAllX && px >= grid.rect.x && px <= grid.rect.right())) continue;
        if (apType == "shadow") {
            float bandW = 24.0f;
            for (const auto& xa : ctx.coordMgr.xAxes()) {
                if (xa && xa->gridIndex == grid.index) {
                    bandW = (std::max)(8.0f, xa->getBandWidth());
                    break;
                }
            }
            auto* sh = group->addNew<zr::Rect>();
            sh->rx = std::clamp(px - bandW * 0.5f, grid.rect.x, grid.rect.right() - bandW);
            sh->ry = grid.rect.y;
            sh->width = bandW;
            sh->height = grid.rect.height;
            sh->silent = true; sh->z = 1;
            sh->style.fill = zr::Paint::solid(zr::Color(0.58f, 0.62f, 0.68f, 0.14f));
        } else {
            // Vertical guide line (synced across all linked stock panes when axisPointer.link is active)
            auto* vl = group->addNew<zr::Line>();
            vl->x1 = px; vl->y1 = grid.rect.y;
            vl->x2 = px; vl->y2 = grid.rect.bottom();
            vl->silent = true; vl->z = 14;
            vl->style.stroke = zr::Paint::solid(lineCol);
            vl->style.lineWidth = 1.0f;
            vl->style.lineDash = {4.0f, 3.0f};

            if (apType == "cross" && isActiveGrid) {
                auto* hl = group->addNew<zr::Line>();
                hl->x1 = grid.rect.x; hl->y1 = py;
                hl->x2 = grid.rect.right(); hl->y2 = py;
                hl->silent = true; hl->z = 14;
                hl->style.stroke = zr::Paint::solid(lineCol);
                hl->style.lineWidth = 1.0f;
                hl->style.lineDash = {4.0f, 3.0f};
            }
        }

        if (showLabel && isActiveGrid) {
            // Axis value pill on bottom X axis
            const std::string tag = !ctx.hovered->name.empty()
                ? ctx.hovered->name
                : util::formatNumber(ctx.hovered->value, 1);
            const float pillW = (std::max)(34.0f, static_cast<float>(tag.size()) * 6.5f + 12.0f);
            auto* pill = group->addNew<zr::Rect>();
            pill->rx = std::clamp(px - pillW * 0.5f, grid.rect.x, grid.rect.right() - pillW);
            pill->ry = grid.rect.bottom() + 2.0f;
            pill->width = pillW; pill->height = 18.0f;
            pill->setRadius(3.0f);
            pill->silent = true; pill->z = 15;
            pill->style.fill = zr::Paint::solid(zr::Color(0.28f, 0.30f, 0.34f, 0.92f));

            auto* pt = group->addNew<zr::Text>();
            pt->text = tag;
            pt->tx = pill->rx + pillW * 0.5f;
            pt->ty = pill->ry + 9.0f;
            pt->silent = true; pt->z = 16;
            pt->style.fontFamily = ctx.ecModel.fontFamily();
            pt->style.fontSize = 10.0f;
            pt->style.textAlign = zr::TextAlign::Center;
            pt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            pt->style.textFill = zr::Color::White;
            pt->style.hasTextFill = true;
        }
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

// ============================================================================
// 7. Toolbox Component (echarts/src/component/toolbox)
// ============================================================================
void renderToolbox(RenderContext& ctx) {
    const auto tb = ctx.ecModel.getComponent("toolbox", 0);
    if (!tb || !tb->getBool("show", true, true)) return;
    const auto* featOpt = tb->getRaw("feature", true);
    if (!featOpt || !featOpt->is_object()) return;

    struct BtnSpec {
        std::string featureId;
        std::string badge;
    };
    std::vector<BtnSpec> buttons;

    auto isEnabled = [&](const char* key) {
        if (!featOpt->contains(key)) return false;
        const auto& v = (*featOpt)[key];
        if (v.is_boolean()) return v.get<bool>();
        if (v.is_object()) return v.value("show", true);
        return false;
    };

    if (isEnabled("dataZoom")) buttons.push_back({"dataZoom", "Z"});
    if (isEnabled("dataView")) buttons.push_back({"dataView", "D"});
    if (isEnabled("magicType")) {
        const auto& mt = (*featOpt)["magicType"];
        if (mt.is_object() && mt.contains("type") && mt["type"].is_array()) {
            for (const auto& t : mt["type"]) {
                if (!t.is_string()) continue;
                const auto& ts = t.get_ref<const std::string&>();
                if (ts == "line") buttons.push_back({"magicType:line", "L"});
                else if (ts == "bar") buttons.push_back({"magicType:bar", "B"});
                else if (ts == "stack") buttons.push_back({"magicType:stack", "S"});
            }
        } else {
            buttons.push_back({"magicType:line", "L"});
            buttons.push_back({"magicType:bar", "B"});
        }
    }
    if (isEnabled("restore")) buttons.push_back({"restore", "R"});
    if (isEnabled("saveAsImage")) buttons.push_back({"saveAsImage", "I"});

    if (buttons.empty()) return;

    const float itemSize = tb->getFloat("itemSize", 16.0f, true);
    const float itemGap = tb->getFloat("itemGap", 8.0f, true);
    const float btnSize = (std::max)(18.0f, itemSize + 4.0f);
    const float totalW = static_cast<float>(buttons.size()) * btnSize +
                         static_cast<float>(buttons.size() - 1) * itemGap;

    float x = ctx.width - totalW - 14.0f;
    float y = 10.0f;
    if (tb->has("left", true)) x = static_cast<float>(util::parsePercent(*tb->getRaw("left", true), ctx.width, x));
    else if (tb->has("right", true)) x = ctx.width - totalW - static_cast<float>(util::parsePercent(*tb->getRaw("right", true), ctx.width, 14.0));
    if (tb->has("top", true)) y = static_cast<float>(util::parsePercent(*tb->getRaw("top", true), ctx.height, y));

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-toolbox";
    group->z = 16;

    const zr::Color iconCol = ctx.ecModel.axisLabelColor();
    const zr::Color activeCol = ctx.ecModel.getPaletteColor(0);

    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const float bx = x + static_cast<float>(i) * (btnSize + itemGap);
        const bool isActive =
            (buttons[i].featureId == "dataView" && ctx.ecModel.dataViewVisible()) ||
            (buttons[i].featureId == "magicType:" + ctx.ecModel.magicTypeOverride());

        auto* box = group->addNew<zr::Rect>();
        box->rx = bx; box->ry = y; box->width = btnSize; box->height = btnSize;
        box->setRadius(4.0f);
        box->z = 16;
        box->style.fill = zr::Paint::solid(isActive ? util::withAlpha(activeCol, 0.16f)
                                                    : util::withAlpha(ctx.ecModel.splitLineColor(), 0.35f));
        box->style.stroke = zr::Paint::solid(isActive ? activeCol : util::withAlpha(iconCol, 0.55f));
        box->style.lineWidth = 1.0f;
        box->ecData.componentMainType = "toolbox";
        box->ecData.isToolboxButton = true;
        box->ecData.toolboxFeature = buttons[i].featureId;

        auto* lbl = group->addNew<zr::Text>();
        lbl->text = buttons[i].badge;
        lbl->tx = bx + btnSize * 0.5f;
        lbl->ty = y + btnSize * 0.5f;
        lbl->silent = true;
        lbl->z = 17;
        lbl->style.fontFamily = ctx.ecModel.fontFamily();
        lbl->style.fontSize = 10.0f;
        lbl->style.fontBold = true;
        lbl->style.textAlign = zr::TextAlign::Center;
        lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        lbl->style.textFill = isActive ? activeCol : iconCol;
        lbl->style.hasTextFill = true;
    }

    ctx.storage.addRoot(group);
}

void renderDataViewOverlay(RenderContext& ctx) {
    if (!ctx.ecModel.dataViewVisible()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-dataview";
    group->z = 22;

    const zr::BoundingRect card{32.0f, 44.0f, (std::max)(180.0f, ctx.width - 64.0f),
                                (std::max)(120.0f, ctx.height - 88.0f)};
    auto* bg = group->addNew<zr::Rect>();
    bg->rx = card.x; bg->ry = card.y; bg->width = card.width; bg->height = card.height;
    bg->setRadius(6.0f); bg->z = 22;
    bg->style.fill = zr::Paint::solid(ctx.ecModel.isDarkMode()
        ? zr::Color(0.11f, 0.12f, 0.15f, 0.96f)
        : zr::Color(0.99f, 0.99f, 1.0f, 0.96f));
    bg->style.stroke = zr::Paint::solid(ctx.ecModel.axisLineColor());
    bg->style.lineWidth = 1.2f;

    auto* hdr = group->addNew<zr::Text>();
    hdr->text = "Data View";
    hdr->tx = card.x + 14.0f; hdr->ty = card.y + 12.0f;
    hdr->silent = true; hdr->z = 23;
    hdr->style.fontFamily = ctx.ecModel.fontFamily();
    hdr->style.fontSize = 13.0f; hdr->style.fontBold = true;
    hdr->style.textFill = ctx.ecModel.textColor();
    hdr->style.hasTextFill = true;

    float y = card.y + 36.0f;
    for (const auto& s : ctx.ecModel.series()) {
        if (y > card.bottom() - 20.0f) break;
        std::string line = s->name() + ": ";
        const std::size_t lim = (std::min)(s->data().count(), std::size_t(8));
        for (std::size_t i = 0; i < lim; ++i) {
            if (i > 0) line += ", ";
            line += util::formatNumber(s->data().item(i).primaryValue(), 1);
        }
        auto* row = group->addNew<zr::Text>();
        row->text = line;
        row->tx = card.x + 14.0f; row->ty = y;
        row->silent = true; row->z = 23;
        row->style.fontFamily = ctx.ecModel.fontFamily();
        row->style.fontSize = 11.0f;
        row->style.textFill = ctx.ecModel.axisLabelColor();
        row->style.hasTextFill = true;
        y += 18.0f;
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 8. Timeline Component (echarts/src/component/timeline)
// ============================================================================
void renderTimeline(RenderContext& ctx, int currentIndex, bool isPlaying) {
    const auto tl = ctx.ecModel.getComponent("timeline", 0);
    if (!tl || !tl->getBool("show", true, true)) return;
    const auto* dataOpt = tl->getRaw("data", true);
    if (!dataOpt || !dataOpt->is_array() || dataOpt->empty()) return;

    const std::size_t count = dataOpt->size();
    const float y = ctx.height - 24.0f;
    const float ctrlX = 24.0f;
    const float railLeft = ctrlX + 62.0f;
    const float railRight = (std::max)(railLeft + 40.0f, ctx.width - 28.0f);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-timeline";
    group->z = 15;

    const zr::Color accent = ctx.ecModel.getPaletteColor(0);
    const zr::Color railCol = ctx.ecModel.splitLineColor();
    const zr::Color textCol = ctx.ecModel.axisLabelColor();

    // Control buttons: Prev, Play/Pause, Next
    auto addCtrlBtn = [&](float cx, const std::string& label, const std::string& act) {
        auto* c = group->addNew<zr::Circle>();
        c->cx = cx; c->cy = y; c->r = 9.0f; c->z = 15;
        c->style.fill = zr::Paint::solid(zr::Color::White);
        c->style.stroke = zr::Paint::solid(accent);
        c->style.lineWidth = 1.2f;
        c->ecData.componentMainType = "timeline";
        c->ecData.isTimelineControl = true;
        c->ecData.timelineAction = act;

        auto* t = group->addNew<zr::Text>();
        t->text = label;
        t->tx = cx; t->ty = y;
        t->silent = true; t->z = 16;
        t->style.fontFamily = ctx.ecModel.fontFamily();
        t->style.fontSize = 9.0f; t->style.fontBold = true;
        t->style.textAlign = zr::TextAlign::Center;
        t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        t->style.textFill = accent;
        t->style.hasTextFill = true;
    };
    addCtrlBtn(ctrlX, "<", "prev");
    addCtrlBtn(ctrlX + 22.0f, isPlaying ? "||" : ">", "play");
    addCtrlBtn(ctrlX + 44.0f, ">|", "next");

    // Rail line
    auto* rail = group->addNew<zr::Line>();
    rail->x1 = railLeft; rail->y1 = y;
    rail->x2 = railRight; rail->y2 = y;
    rail->silent = true; rail->z = 14;
    rail->style.stroke = zr::Paint::solid(railCol);
    rail->style.lineWidth = 2.0f;

    // Progress fill up to currentIndex
    const int clampedCur = std::clamp(currentIndex, 0, static_cast<int>(count) - 1);
    const float curT = count > 1
        ? static_cast<float>(clampedCur) / static_cast<float>(count - 1)
        : 0.0f;
    const float curX = railLeft + (railRight - railLeft) * curT;

    auto* prog = group->addNew<zr::Line>();
    prog->x1 = railLeft; prog->y1 = y;
    prog->x2 = curX; prog->y2 = y;
    prog->silent = true; prog->z = 15;
    prog->style.stroke = zr::Paint::solid(accent);
    prog->style.lineWidth = 2.4f;

    // Nodes + labels
    for (std::size_t i = 0; i < count; ++i) {
        const float t = count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.5f;
        const float nx = railLeft + (railRight - railLeft) * t;
        const bool isCur = static_cast<int>(i) == clampedCur;

        auto* node = group->addNew<zr::Circle>();
        node->cx = nx; node->cy = y;
        node->r = isCur ? 6.0f : 4.0f;
        node->z = isCur ? 17 : 16;
        node->style.fill = zr::Paint::solid(isCur ? accent : zr::Color::White);
        node->style.stroke = zr::Paint::solid(accent);
        node->style.lineWidth = 1.5f;
        node->ecData.componentMainType = "timeline";
        node->ecData.isTimelineControl = true;
        node->ecData.timelineAction = "goto";
        node->ecData.timelineIndex = static_cast<int>(i);

        const std::string lblStr = jsonLabel((*dataOpt)[i]);
        if (!lblStr.empty()) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = lblStr;
            lbl->tx = nx; lbl->ty = y + 11.0f;
            lbl->silent = true; lbl->z = 16;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = 10.0f;
            lbl->style.fontBold = isCur;
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Top;
            lbl->style.textFill = isCur ? accent : textCol;
            lbl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

// ============================================================================
// 9. Brush Component (echarts/src/component/brush)
// ============================================================================
void renderBrush(RenderContext& ctx) {
    const auto& areas = ctx.ecModel.brushAreas();
    if (areas.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-brush";
    group->z = 15;

    const zr::Color accent = ctx.ecModel.getPaletteColor(0);

    for (const auto& area : areas) {
        if (area.brushType == "polygon" && area.polygon.size() >= 3) {
            auto* poly = group->addNew<zr::Polygon>();
            poly->points = area.polygon;
            poly->silent = true; poly->z = 15;
            poly->style.fill = zr::Paint::solid(util::withAlpha(accent, 0.16f));
            poly->style.stroke = zr::Paint::solid(util::withAlpha(accent, 0.85f));
            poly->style.lineWidth = 1.2f;
        } else {
            zr::BoundingRect r = area.rect;
            if (area.coordSpace) {
                if (auto cart = ctx.coordMgr.getCartesian(0, 0)) {
                    const float x0 = cart->xAxis ? cart->xAxis->dataToCoord(area.rangeX0) : cart->rect.x;
                    const float x1 = cart->xAxis ? cart->xAxis->dataToCoord(area.rangeX1) : cart->rect.right();
                    const float y0 = (area.brushType == "lineX")
                        ? cart->rect.y
                        : (cart->yAxis ? cart->yAxis->dataToCoord(area.rangeY0) : cart->rect.y);
                    const float y1 = (area.brushType == "lineX")
                        ? cart->rect.bottom()
                        : (cart->yAxis ? cart->yAxis->dataToCoord(area.rangeY1) : cart->rect.bottom());
                    r = {(std::min)(x0, x1), (std::min)(y0, y1), std::abs(x1 - x0), std::abs(y1 - y0)};
                }
            }
            if (r.width > 1.0f && r.height > 1.0f) {
                auto* rect = group->addNew<zr::Rect>();
                rect->rx = r.x; rect->ry = r.y; rect->width = r.width; rect->height = r.height;
                rect->silent = true; rect->z = 15;
                rect->style.fill = zr::Paint::solid(util::withAlpha(accent, 0.16f));
                rect->style.stroke = zr::Paint::solid(util::withAlpha(accent, 0.85f));
                rect->style.lineWidth = 1.2f;
            }
        }
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

// ============================================================================
// 10. Thumbnail Minimap Component (ECharts 6.1.0 — echarts/src/component/thumbnail)
// ============================================================================
void renderThumbnail(RenderContext& ctx) {
    const auto& thumbs = ctx.ecModel.getComponents("thumbnail");
    if (thumbs.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-thumbnail";
    group->z = 18;

    // Snapshot current display list bounding box & datum positions before adding thumbnail
    const auto displayList = ctx.storage.getDisplayList();
    zr::BoundingRect sceneBounds;
    std::vector<std::pair<zr::Vec2, zr::Color>> miniDots;
    for (const zr::Displayable* el : displayList) {
        if (!el || el->ignore || el->invisible || !el->ecData.hasDatum) continue;
        const zr::BoundingRect br = el->getWorldTransform().transformRect(el->getBoundingRect());
        sceneBounds.unionWith(br);
        zr::Color col = ctx.ecModel.getPaletteColor(0);
        if (el->style.fill.type == zr::Paint::Type::Solid && el->style.fill.color.a > 0.0f) {
            col = el->style.fill.color;
        } else if (el->style.stroke.type == zr::Paint::Type::Solid && el->style.stroke.color.a > 0.0f) {
            col = el->style.stroke.color;
        }
        miniDots.push_back({{br.cx(), br.cy()}, col});
    }
    if (sceneBounds.empty()) {
        sceneBounds = {0.0f, 0.0f, ctx.width, ctx.height};
    }

    for (const auto& tm : thumbs) {
        if (!tm->getBool("show", true, true)) continue;

        util::BoxLayoutParams lp;
        lp.width = tm->has("width", true) ? *tm->getRaw("width", true) : Option("22%");
        lp.height = tm->has("height", true) ? *tm->getRaw("height", true) : Option("22%");
        if (tm->has("left", true)) lp.left = *tm->getRaw("left", true);
        else lp.right = tm->has("right", true) ? *tm->getRaw("right", true) : Option(10.0);
        if (tm->has("top", true)) lp.top = *tm->getRaw("top", true);
        else lp.bottom = tm->has("bottom", true) ? *tm->getRaw("bottom", true) : Option(10.0);
        const zr::BoundingRect box = util::getLayoutRect(lp, ctx.width, ctx.height);

        const auto is = tm->getModel("itemStyle");
        const auto ws = tm->getModel("windowStyle");

        auto* card = group->addNew<zr::Rect>();
        card->rx = box.x; card->ry = box.y; card->width = box.width; card->height = box.height;
        card->setRadius(4.0f);
        card->silent = true; card->z = 18;
        card->style.fill = zr::Paint::solid(is.getColor("color", true).value_or(
            ctx.ecModel.isDarkMode() ? zr::Color(0.12f, 0.13f, 0.16f, 0.92f)
                                     : zr::Color(1.0f, 1.0f, 1.0f, 0.92f)));
        card->style.stroke = zr::Paint::solid(is.getColor("borderColor", true)
            .value_or(ctx.ecModel.splitLineColor()));
        card->style.lineWidth = is.getFloat("borderWidth", 1.5f, true);

        // Miniaturized datum preview inside thumbnail box
        const float pad = 6.0f;
        const float innerW = (std::max)(8.0f, box.width - pad * 2.0f);
        const float innerH = (std::max)(8.0f, box.height - pad * 2.0f);
        const float sx = innerW / (std::max)(1.0f, sceneBounds.width);
        const float sy = innerH / (std::max)(1.0f, sceneBounds.height);
        const float sc = (std::min)(sx, sy);
        const float ox = box.x + pad + (innerW - sceneBounds.width * sc) * 0.5f;
        const float oy = box.y + pad + (innerH - sceneBounds.height * sc) * 0.5f;

        for (const auto& [pt, col] : miniDots) {
            auto* dot = group->addNew<zr::Circle>();
            dot->cx = ox + (pt.x - sceneBounds.x) * sc;
            dot->cy = oy + (pt.y - sceneBounds.y) * sc;
            dot->r = 2.0f;
            dot->silent = true; dot->z = 19;
            dot->style.fill = zr::Paint::solid(col);
        }

        // Viewport indicator window rectangle
        auto* win = group->addNew<zr::Rect>();
        win->rx = ox; win->ry = oy;
        win->width = sceneBounds.width * sc;
        win->height = sceneBounds.height * sc;
        win->silent = true; win->z = 20;
        win->style.fill = zr::Paint::solid(util::withAlpha(
            ws.getColor("color", true).value_or(ctx.ecModel.axisLineColor()),
            ws.getFloat("opacity", 0.18f, true)));
        win->style.stroke = zr::Paint::solid(
            ws.getColor("borderColor", true).value_or(ctx.ecModel.axisLineColor()));
        win->style.lineWidth = ws.getFloat("borderWidth", 1.0f, true);
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

// ============================================================================
// 11. Label Layout Overlap Avoidance Pass (echarts/src/label/labelLayoutHelper.ts)
// ============================================================================
void applyLabelLayoutPass(RenderContext& ctx) {
    bool hideOverlap = false;
    std::string moveOverlap;
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->has("labelLayout", true)) continue;
        const auto ll = s->getModel("labelLayout");
        if (ll.getBool("hideOverlap", false, true)) hideOverlap = true;
        const std::string mo = ll.getString("moveOverlap", "", true);
        if (!mo.empty()) moveOverlap = mo;
    }
    if (!hideOverlap && moveOverlap.empty()) return;

    const auto& list = ctx.storage.getDisplayList();
    std::vector<zr::BoundingRect> placed;
    // Reserve the entire marker layer before placing its labels. A label
    // near the start of a streamed series must avoid later markers too.
    for (const auto* el : list) {
        if (!el || el->ignore || el->invisible || el->type() != zr::ElementType::Text) continue;
        const auto& anchor = static_cast<const zr::Text*>(el)->labelAnchor;
        if (anchor) placed.push_back(*anchor);
    }

    for (zr::Displayable* el : list) {
        if (!el || el->ignore || el->invisible || el->type() != zr::ElementType::Text) continue;
        if (!el->ecData.isSeriesLabel) continue;

        auto* txt = static_cast<zr::Text*>(el);
        zr::BoundingRect br = txt->getBoundingRect();
        if (txt->labelAnchor) {
            const auto& a = *txt->labelAnchor;
            const float w = br.width, h = br.height, gap = 3.0f;
            const zr::BoundingRect choices[] = {
                {a.cx() - w/2, a.y - gap - h, w, h},
                {a.right() + gap, a.cy() - h/2, w, h},
                {a.x - gap - w, a.cy() - h/2, w, h},
                {a.cx() - w/2, a.bottom() + gap, w, h}
            };
            txt->invisible = true;
            if (a.cx() < 0 || a.cx() > ctx.width || a.cy() < 0 || a.cy() > ctx.height) continue;
            for (const auto& box : choices) {
                if (box.x < 0 || box.y < 0 || box.right() > ctx.width || box.bottom() > ctx.height) continue;
                if (std::any_of(placed.begin(), placed.end(), [&](const auto& r) { return box.intersect(r); }))
                    continue;
                txt->tx += box.x - br.x;
                txt->ty += box.y - br.y;
                txt->invisible = false;
                placed.push_back(box);
                break;
            }
            continue;
        }
        bool overlaps = false;
        for (const auto& prev : placed) {
            if (br.intersect(prev)) {
                overlaps = true;
                break;
            }
        }
        if (overlaps) {
            if (moveOverlap == "shiftY") {
                for (int tries = 0; tries < 6; ++tries) {
                    txt->ty -= (br.height + 2.0f);
                    br = txt->getBoundingRect();
                    bool still = false;
                    for (const auto& prev : placed) {
                        if (br.intersect(prev)) { still = true; break; }
                    }
                    if (!still) { overlaps = false; break; }
                }
            } else if (moveOverlap == "shiftX") {
                for (int tries = 0; tries < 6; ++tries) {
                    txt->tx += (br.width + 4.0f);
                    br = txt->getBoundingRect();
                    bool still = false;
                    for (const auto& prev : placed) {
                        if (br.intersect(prev)) { still = true; break; }
                    }
                    if (!still) { overlaps = false; break; }
                }
            }
            if (overlaps && hideOverlap) {
                txt->invisible = true;
                continue;
            }
        }
        placed.push_back(br);
    }
}

} // namespace gChart::component
