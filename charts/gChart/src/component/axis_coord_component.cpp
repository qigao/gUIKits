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

void renderGridAndAxes(RenderContext& ctx) {
    const auto& grids = ctx.coordMgr.grids();
    if (grids.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-cartesian-axes";
    group->z = 0;

    // 1. Grid background & optional border
    for (const auto& g : grids) {
        if (!g.model || !g.model->getBool("show", false, true)) continue;
        auto* bg = group->addNew<zr::Rect>();
        bg->rx = g.rect.x; bg->ry = g.rect.y;
        bg->width = g.rect.width; bg->height = g.rect.height;
        bg->silent = true;
        bg->z = 0;
        if (auto bgc = g.model->getColor("backgroundColor", true)) {
            bg->style.fill = zr::Paint::solid(*bgc);
        }
        bg->style.stroke = zr::Paint::solid(
            g.model->getColor("borderColor", true).value_or(ctx.ecModel.splitLineColor()));
        bg->style.lineWidth = g.model->getFloat("borderWidth", 1.0f, true);
    }

    const zr::Color axisLineColor = ctx.ecModel.axisLineColor();
    const zr::Color axisLabelColor = ctx.ecModel.axisLabelColor();
    const zr::Color splitLineColor = ctx.ecModel.splitLineColor();

    // 2. X Axes
    for (const auto& xAxis : ctx.coordMgr.xAxes()) {
        if (!xAxis || !xAxis->model || !xAxis->model->getBool("show", true, true)) continue;
        if (xAxis->gridIndex < 0 || static_cast<std::size_t>(xAxis->gridIndex) >= grids.size()) continue;
        const auto& rect = grids[static_cast<std::size_t>(xAxis->gridIndex)].rect;
        const auto& am = *xAxis->model;
        const bool isTop = (xAxis->position == "top");
        const float axisY = isTop ? rect.y : rect.bottom();

        // Split lines (default off for category, on for value only if requested)
        const auto slModel = am.getModel("splitLine");
        const bool showSplit = slModel.getBool("show", xAxis->type() == AxisType::Value && !ctx.coordMgr.yAxes().empty() && ctx.coordMgr.yAxes()[0]->type() == AxisType::Value, true);
        const auto ticks = xAxis->getTicksCoords();

        // Split areas (alternating bands)
        const auto saModel = am.getModel("splitArea");
        if (saModel.getBool("show", false, true) && ticks.size() >= 2) {
            const zr::Color bandCol = ctx.ecModel.isDarkMode()
                ? zr::Color(1.0f, 1.0f, 1.0f, 0.04f)
                : zr::Color(0.86f, 0.88f, 0.92f, 0.22f);
            for (std::size_t i = 0; i + 1 < ticks.size(); i += 2) {
                auto* band = group->addNew<zr::Rect>();
                band->rx = (std::min)(ticks[i].coord, ticks[i + 1].coord);
                band->ry = rect.y;
                band->width = std::abs(ticks[i + 1].coord - ticks[i].coord);
                band->height = rect.height;
                band->silent = true; band->z = 0;
                band->style.fill = zr::Paint::solid(bandCol);
            }
        }

        if (showSplit) {
            const auto slStyle = slModel.getModel("lineStyle");
            const zr::Color col = slStyle.getColor("color", true).value_or(splitLineColor);
            const auto dash = parseLineDash(slStyle.option());
            for (const auto& tk : ticks) {
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = tk.coord; ln->y1 = rect.y;
                ln->x2 = tk.coord; ln->y2 = rect.bottom();
                ln->silent = true; ln->z = 0;
                ln->style.stroke = zr::Paint::solid(col);
                ln->style.lineWidth = slStyle.getFloat("width", 1.0f, true);
                ln->style.lineDash = dash;
            }
        }

        // Minor ticks & minor split lines
        const auto mtModel = am.getModel("minorTick");
        const auto mslModel = am.getModel("minorSplitLine");
        if ((mtModel.getBool("show", false, true) || mslModel.getBool("show", false, true)) && ticks.size() >= 2) {
            const int subN = (std::max)(2, mtModel.getInt("splitNumber", 5, true));
            for (std::size_t i = 0; i + 1 < ticks.size(); ++i) {
                for (int k = 1; k < subN; ++k) {
                    const float mx = ticks[i].coord + (ticks[i + 1].coord - ticks[i].coord) *
                        static_cast<float>(k) / static_cast<float>(subN);
                    if (mtModel.getBool("show", false, true)) {
                        auto* mt = group->addNew<zr::Line>();
                        mt->x1 = mx; mt->y1 = axisY;
                        mt->x2 = mx; mt->y2 = axisY + (isTop ? -2.5f : 2.5f);
                        mt->silent = true; mt->z = 1;
                        mt->style.stroke = zr::Paint::solid(axisLineColor);
                        mt->style.lineWidth = 0.8f;
                    }
                    if (mslModel.getBool("show", false, true)) {
                        auto* msl = group->addNew<zr::Line>();
                        msl->x1 = mx; msl->y1 = rect.y;
                        msl->x2 = mx; msl->y2 = rect.bottom();
                        msl->silent = true; msl->z = 0;
                        msl->style.stroke = zr::Paint::solid(util::withAlpha(splitLineColor, 0.55f));
                        msl->style.lineWidth = 0.6f;
                    }
                }
            }
        }

        // Axis line (supports axisLine.symbol: "arrow" | ["none", "arrow"])
        const auto alModel = am.getModel("axisLine");
        if (alModel.getBool("show", true, true)) {
            const auto alStyle = alModel.getModel("lineStyle");
            const zr::Color alCol = alStyle.getColor("color", true).value_or(axisLineColor);
            auto* ln = group->addNew<zr::Line>();
            ln->x1 = rect.x; ln->y1 = axisY;
            ln->x2 = rect.right(); ln->y2 = axisY;
            ln->silent = true; ln->z = 1;
            ln->style.stroke = zr::Paint::solid(alCol);
            ln->style.lineWidth = alStyle.getFloat("width", 1.0f, true);

            bool arrStart = false, arrEnd = false;
            if (const auto* sym = alModel.getRaw("symbol", true)) {
                if (sym->is_string() && *sym == "arrow") arrEnd = true;
                else if (sym->is_array()) {
                    if (sym->size() >= 1 && (*sym)[0].is_string() && (*sym)[0] == "arrow") arrStart = true;
                    if (sym->size() >= 2 && (*sym)[1].is_string() && (*sym)[1] == "arrow") arrEnd = true;
                }
            }
            if (arrEnd) {
                auto* tri = group->addNew<zr::Polygon>();
                tri->points = {{rect.right() + 4.0f, axisY}, {rect.right() - 4.0f, axisY - 3.5f}, {rect.right() - 4.0f, axisY + 3.5f}};
                tri->silent = true; tri->z = 1;
                tri->style.fill = zr::Paint::solid(alCol);
            }
            if (arrStart) {
                auto* tri = group->addNew<zr::Polygon>();
                tri->points = {{rect.x - 4.0f, axisY}, {rect.x + 4.0f, axisY - 3.5f}, {rect.x + 4.0f, axisY + 3.5f}};
                tri->silent = true; tri->z = 1;
                tri->style.fill = zr::Paint::solid(alCol);
            }
        }

        // Axis ticks & labels
        const auto atModel = am.getModel("axisTick");
        const bool showTick = atModel.getBool("show", xAxis->type() == AxisType::Category, true);
        const auto lblModel = am.getModel("axisLabel");
        const bool showLabel = lblModel.getBool("show", true, true);
        const float lblSize = lblModel.getFloat("fontSize", 11.5f, true);
        const float lblRotateDeg = lblModel.getFloat("rotate", 0.0f, true);
        const std::string lblFmt = lblModel.getString("formatter", "", true);
        const zr::Color lblCol = lblModel.getColor("color", true).value_or(axisLabelColor);

        std::size_t stride = ticks.size() > 1
            ? static_cast<std::size_t>((std::max)(1.0, std::ceil(static_cast<double>(ticks.size()) / (std::max)(2.0, static_cast<double>(rect.width) / 48.0))))
            : 1;
        if (showLabel && xAxis->type() == AxisType::Category && ticks.size() > 1 &&
            std::abs(lblRotateDeg) <= 0.1f && lblFmt.empty() && !(ctx.formatters && ctx.formatters->axisLabel)) {
            // Category centers are evenly spaced. Fit the actual text at
            // that spacing, including short CJK names and emoji labels.
            const float spacing = std::abs(ticks[1].coord - ticks[0].coord);
            if (spacing > 0 && std::isfinite(spacing)) {
                zr::Text measure;
                measure.style.fontSize = lblSize;
                float widest = 0;
                for (const auto& tick : ticks) {
                    measure.text = tick.label;
                    widest = (std::max)(widest, measure.estimatedWidth());
                }
                const double needed = std::ceil((widest + 8.0) / spacing);
                stride = static_cast<std::size_t>(std::clamp(needed, 1.0, static_cast<double>(ticks.size())));
            }
        }

        for (std::size_t i = 0; i < ticks.size(); ++i) {
            const auto& tk = ticks[i];
            if (showTick) {
                auto* tick = group->addNew<zr::Line>();
                tick->x1 = tk.coord; tick->y1 = axisY;
                tick->x2 = tk.coord; tick->y2 = axisY + (isTop ? -4.0f : 4.0f);
                tick->silent = true; tick->z = 1;
                tick->style.stroke = zr::Paint::solid(axisLineColor);
                tick->style.lineWidth = 1.0f;
            }
            if (showLabel && (i % stride == 0)) {
                std::string labelTxt = tk.label;
                if (ctx.formatters && ctx.formatters->axisLabel) {
                    labelTxt = ctx.formatters->axisLabel("x", xAxis->axisIndex, tk.value, tk.label);
                } else if (!lblFmt.empty()) {
                    labelTxt = util::formatTemplate(lblFmt, "", tk.label, tk.label);
                }
                auto* t = group->addNew<zr::Text>();
                t->text = labelTxt;
                t->tx = tk.coord;
                t->ty = isTop ? (axisY - 8.0f) : (axisY + 8.0f);
                if (std::abs(lblRotateDeg) > 0.1f) {
                    t->originX = t->tx;
                    t->originY = t->ty;
                    t->rotation = -lblRotateDeg * kPi / 180.0f;
                }
                t->silent = true; t->z = 2;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = lblSize;
                t->style.textAlign = std::abs(lblRotateDeg) > 0.1f
                    ? (lblRotateDeg > 0.0f ? zr::TextAlign::Right : zr::TextAlign::Left)
                    : zr::TextAlign::Center;
                t->style.textVerticalAlign = isTop ? zr::TextVerticalAlign::Bottom : zr::TextVerticalAlign::Top;
                t->style.textFill = lblCol;
                t->style.hasTextFill = true;
            }
        }

        // Axis name (supports nameLocation: "start"|"middle"|"center"|"end", nameGap, nameTextStyle)
        const std::string axisName = am.getString("name", "", true);
        if (!axisName.empty()) {
            const std::string loc = am.getString("nameLocation", "middle", true);
            const auto nts = am.getModel("nameTextStyle");
            const float gap = am.getFloat("nameGap", (loc == "end" || loc == "start") ? 12.0f : 26.0f, true);
            auto* nt = group->addNew<zr::Text>();
            nt->text = axisName;
            if (loc == "end") {
                nt->tx = rect.right() + gap;
                nt->ty = axisY;
                nt->style.textAlign = zr::TextAlign::Left;
                nt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            } else if (loc == "start") {
                nt->tx = rect.x - gap;
                nt->ty = axisY;
                nt->style.textAlign = zr::TextAlign::Right;
                nt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            } else {
                nt->tx = rect.cx();
                nt->ty = isTop ? (axisY - gap) : (axisY + gap);
                nt->style.textAlign = zr::TextAlign::Center;
                nt->style.textVerticalAlign = isTop ? zr::TextVerticalAlign::Bottom : zr::TextVerticalAlign::Top;
            }
            nt->silent = true; nt->z = 2;
            nt->style.fontFamily = ctx.ecModel.fontFamily();
            nt->style.fontSize = nts.getFloat("fontSize", 12.0f, true);
            nt->style.fontBold = nts.getString("fontWeight", "normal", true) == "bold";
            nt->style.textFill = nts.getColor("color", true).value_or(lblCol);
            nt->style.hasTextFill = true;
        }
    }

    // 3. Y Axes
    for (const auto& yAxis : ctx.coordMgr.yAxes()) {
        if (!yAxis || !yAxis->model || !yAxis->model->getBool("show", true, true)) continue;
        if (yAxis->gridIndex < 0 || static_cast<std::size_t>(yAxis->gridIndex) >= grids.size()) continue;
        const auto& rect = grids[static_cast<std::size_t>(yAxis->gridIndex)].rect;
        const auto& am = *yAxis->model;
        const bool isRight = (yAxis->position == "right") || (yAxis->axisIndex == 1 && !am.has("position", true));
        const float axisX = isRight ? rect.right() : rect.x;
        const auto ticks = yAxis->getTicksCoords();

        // Split areas on Y axis
        const auto saModel = am.getModel("splitArea");
        if (saModel.getBool("show", false, true) && ticks.size() >= 2) {
            const zr::Color bandCol = ctx.ecModel.isDarkMode()
                ? zr::Color(1.0f, 1.0f, 1.0f, 0.04f)
                : zr::Color(0.86f, 0.88f, 0.92f, 0.22f);
            for (std::size_t i = 0; i + 1 < ticks.size(); i += 2) {
                auto* band = group->addNew<zr::Rect>();
                band->rx = rect.x;
                band->ry = (std::min)(ticks[i].coord, ticks[i + 1].coord);
                band->width = rect.width;
                band->height = std::abs(ticks[i + 1].coord - ticks[i].coord);
                band->silent = true; band->z = 0;
                band->style.fill = zr::Paint::solid(bandCol);
            }
        }

        // Split lines (default on for value Y axis, off for category Y axis)
        const auto slModel = am.getModel("splitLine");
        const bool showSplit = slModel.getBool("show", yAxis->type() != AxisType::Category && yAxis->axisIndex == 0, true);
        if (showSplit) {
            const auto slStyle = slModel.getModel("lineStyle");
            const zr::Color col = slStyle.getColor("color", true).value_or(splitLineColor);
            const auto dash = parseLineDash(slStyle.option());
            for (const auto& tk : ticks) {
                auto* ln = group->addNew<zr::Line>();
                ln->x1 = rect.x; ln->y1 = tk.coord;
                ln->x2 = rect.right(); ln->y2 = tk.coord;
                ln->silent = true; ln->z = 0;
                ln->style.stroke = zr::Paint::solid(col);
                ln->style.lineWidth = slStyle.getFloat("width", 1.0f, true);
                ln->style.lineDash = dash;
            }
        }

        // Minor ticks & minor split lines on Y axis
        const auto mtModel = am.getModel("minorTick");
        const auto mslModel = am.getModel("minorSplitLine");
        if ((mtModel.getBool("show", false, true) || mslModel.getBool("show", false, true)) && ticks.size() >= 2) {
            const int subN = (std::max)(2, mtModel.getInt("splitNumber", 5, true));
            for (std::size_t i = 0; i + 1 < ticks.size(); ++i) {
                for (int k = 1; k < subN; ++k) {
                    const float my = ticks[i].coord + (ticks[i + 1].coord - ticks[i].coord) *
                        static_cast<float>(k) / static_cast<float>(subN);
                    if (mtModel.getBool("show", false, true)) {
                        auto* mt = group->addNew<zr::Line>();
                        mt->x1 = axisX; mt->y1 = my;
                        mt->x2 = axisX + (isRight ? 2.5f : -2.5f); mt->y2 = my;
                        mt->silent = true; mt->z = 1;
                        mt->style.stroke = zr::Paint::solid(axisLineColor);
                        mt->style.lineWidth = 0.8f;
                    }
                    if (mslModel.getBool("show", false, true)) {
                        auto* msl = group->addNew<zr::Line>();
                        msl->x1 = rect.x; msl->y1 = my;
                        msl->x2 = rect.right(); msl->y2 = my;
                        msl->silent = true; msl->z = 0;
                        msl->style.stroke = zr::Paint::solid(util::withAlpha(splitLineColor, 0.55f));
                        msl->style.lineWidth = 0.6f;
                    }
                }
            }
        }

        // Axis line (ECharts default: hidden for value Y axis unless explicitly shown, shown for category)
        const auto alModel = am.getModel("axisLine");
        if (alModel.getBool("show", yAxis->type() == AxisType::Category, true)) {
            const auto alStyle = alModel.getModel("lineStyle");
            const zr::Color alCol = alStyle.getColor("color", true).value_or(axisLineColor);
            auto* ln = group->addNew<zr::Line>();
            ln->x1 = axisX; ln->y1 = rect.y;
            ln->x2 = axisX; ln->y2 = rect.bottom();
            ln->silent = true; ln->z = 1;
            ln->style.stroke = zr::Paint::solid(alCol);
            ln->style.lineWidth = alStyle.getFloat("width", 1.0f, true);

            bool arrStart = false, arrEnd = false;
            if (const auto* sym = alModel.getRaw("symbol", true)) {
                if (sym->is_string() && *sym == "arrow") arrEnd = true;
                else if (sym->is_array()) {
                    if (sym->size() >= 1 && (*sym)[0].is_string() && (*sym)[0] == "arrow") arrStart = true;
                    if (sym->size() >= 2 && (*sym)[1].is_string() && (*sym)[1] == "arrow") arrEnd = true;
                }
            }
            if (arrEnd) {
                auto* tri = group->addNew<zr::Polygon>();
                tri->points = {{axisX, rect.y - 4.0f}, {axisX - 3.5f, rect.y + 4.0f}, {axisX + 3.5f, rect.y + 4.0f}};
                tri->silent = true; tri->z = 1;
                tri->style.fill = zr::Paint::solid(alCol);
            }
            if (arrStart) {
                auto* tri = group->addNew<zr::Polygon>();
                tri->points = {{axisX, rect.bottom() + 4.0f}, {axisX - 3.5f, rect.bottom() - 4.0f}, {axisX + 3.5f, rect.bottom() - 4.0f}};
                tri->silent = true; tri->z = 1;
                tri->style.fill = zr::Paint::solid(alCol);
            }
        }

        const auto lblModel = am.getModel("axisLabel");
        const bool showLabel = lblModel.getBool("show", true, true);
        const float lblSize = lblModel.getFloat("fontSize", 11.5f, true);
        const std::string lblFmt = lblModel.getString("formatter", "", true);
        const zr::Color lblCol = lblModel.getColor("color", true).value_or(axisLabelColor);

        for (const auto& tk : ticks) {
            if (showLabel) {
                std::string labelTxt = tk.label;
                if (ctx.formatters && ctx.formatters->axisLabel) {
                    labelTxt = ctx.formatters->axisLabel("y", yAxis->axisIndex, tk.value, tk.label);
                } else if (!lblFmt.empty()) {
                    labelTxt = util::formatTemplate(lblFmt, "", tk.label, tk.label);
                }
                auto* t = group->addNew<zr::Text>();
                t->text = labelTxt;
                t->tx = isRight ? (axisX + 8.0f) : (axisX - 8.0f);
                t->ty = tk.coord;
                t->silent = true; t->z = 2;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = lblSize;
                t->style.textAlign = isRight ? zr::TextAlign::Left : zr::TextAlign::Right;
                t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                t->style.textFill = lblCol;
                t->style.hasTextFill = true;
            }
        }

        const std::string axisName = am.getString("name", "", true);
        if (!axisName.empty()) {
            const std::string loc = am.getString("nameLocation", "end", true);
            const auto nts = am.getModel("nameTextStyle");
            const float gap = am.getFloat("nameGap", (loc == "middle" || loc == "center") ? 38.0f : 14.0f, true);
            auto* nt = group->addNew<zr::Text>();
            nt->text = axisName;
            if (loc == "middle" || loc == "center") {
                nt->tx = isRight ? (axisX + gap) : (axisX - gap);
                nt->ty = rect.cy();
                nt->originX = nt->tx;
                nt->originY = nt->ty;
                nt->rotation = isRight ? (kPi * 0.5f) : (-kPi * 0.5f);
                nt->style.textAlign = zr::TextAlign::Center;
                nt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            } else if (loc == "start") {
                nt->tx = isRight ? (axisX + 6.0f) : (axisX - 6.0f);
                nt->ty = rect.bottom() + gap;
                nt->style.textAlign = isRight ? zr::TextAlign::Left : zr::TextAlign::Right;
                nt->style.textVerticalAlign = zr::TextVerticalAlign::Top;
            } else {
                nt->tx = isRight ? (axisX + 6.0f) : (axisX - 6.0f);
                nt->ty = rect.y - gap;
                nt->style.textAlign = isRight ? zr::TextAlign::Left : zr::TextAlign::Right;
                nt->style.textVerticalAlign = zr::TextVerticalAlign::Bottom;
            }
            nt->silent = true; nt->z = 2;
            nt->style.fontFamily = ctx.ecModel.fontFamily();
            nt->style.fontSize = nts.getFloat("fontSize", 12.0f, true);
            nt->style.fontBold = nts.getString("fontWeight", "normal", true) == "bold";
            nt->style.textFill = nts.getColor("color", true).value_or(lblCol);
            nt->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

void renderPolarAxes(RenderContext& ctx) {
    const auto& polars = ctx.coordMgr.polars();
    if (polars.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-polar-axes";
    group->z = 0;

    const zr::Color splitCol = ctx.ecModel.splitLineColor();
    const zr::Color labelCol = ctx.ecModel.axisLabelColor();

    for (const auto& pc : polars) {
        if (pc.radiusAxis && (!pc.radiusAxis->model || pc.radiusAxis->model->getBool("show", true, true))) {
            for (const auto& tk : pc.radiusAxis->getTicksCoords()) {
                if (tk.coord <= 0.5f) continue;
                auto* ring = group->addNew<zr::Circle>();
                ring->cx = pc.cx; ring->cy = pc.cy; ring->r = tk.coord;
                ring->silent = true; ring->z = 0;
                ring->style.stroke = zr::Paint::solid(splitCol);
                ring->style.lineWidth = 1.0f;
            }
        }
        if (pc.angleAxis && (!pc.angleAxis->model || pc.angleAxis->model->getBool("show", true, true))) {
            for (const auto& tk : pc.angleAxis->getTicksCoords()) {
                const float x1 = pc.cx + pc.r * std::cos(tk.coord);
                const float y1 = pc.cy + pc.r * std::sin(tk.coord);
                auto* spoke = group->addNew<zr::Line>();
                spoke->x1 = pc.cx; spoke->y1 = pc.cy;
                spoke->x2 = x1; spoke->y2 = y1;
                spoke->silent = true; spoke->z = 0;
                spoke->style.stroke = zr::Paint::solid(splitCol);
                spoke->style.lineWidth = 1.0f;

                if (!tk.label.empty()) {
                    const float lx = pc.cx + (pc.r + 14.0f) * std::cos(tk.coord);
                    const float ly = pc.cy + (pc.r + 14.0f) * std::sin(tk.coord);
                    auto* lbl = group->addNew<zr::Text>();
                    lbl->text = tk.label;
                    lbl->tx = lx; lbl->ty = ly;
                    lbl->silent = true; lbl->z = 2;
                    lbl->style.fontFamily = ctx.ecModel.fontFamily();
                    lbl->style.fontSize = 11.5f;
                    lbl->style.textAlign = zr::TextAlign::Center;
                    lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                    lbl->style.textFill = labelCol;
                    lbl->style.hasTextFill = true;
                }
            }
        }
    }
    ctx.storage.addRoot(group);
}

void renderRadarCoord(RenderContext& ctx) {
    const auto& radars = ctx.coordMgr.radars();
    if (radars.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-radar-coord";
    group->z = 0;

    const zr::Color splitCol = ctx.ecModel.splitLineColor();
    const zr::Color labelCol = ctx.ecModel.axisLabelColor();

    for (const auto& rc : radars) {
        if (rc.indicators.empty()) continue;
        const std::size_t n = rc.indicators.size();

        const bool showSplitArea = rc.model ? rc.model->getModel("splitArea").getBool("show", true, true) : true;
        // Concentric split rings (polygon or circle)
        for (int s = rc.splitNumber; s >= 1; --s) {
            const float rad = rc.radius * static_cast<float>(s) / static_cast<float>(rc.splitNumber);
            if (rc.shape == "circle") {
                auto* c = group->addNew<zr::Circle>();
                c->cx = rc.cx; c->cy = rc.cy; c->r = rad;
                c->silent = true; c->z = 0;
                if (showSplitArea && s % 2 == 1) {
                    c->style.fill = zr::Paint::solid(util::withAlpha(splitCol, 0.16f));
                }
                c->style.stroke = zr::Paint::solid(splitCol);
                c->style.lineWidth = 1.0f;
            } else {
                auto* poly = group->addNew<zr::Polygon>();
                poly->silent = true; poly->z = 0;
                for (std::size_t i = 0; i < n; ++i) {
                    const float a = rc.indicatorAngle(i);
                    poly->points.push_back({rc.cx + rad * std::cos(a), rc.cy + rad * std::sin(a)});
                }
                if (showSplitArea && s % 2 == 1) {
                    poly->style.fill = zr::Paint::solid(util::withAlpha(splitCol, 0.16f));
                }
                poly->style.stroke = zr::Paint::solid(splitCol);
                poly->style.lineWidth = 1.0f;
            }
        }

        // Spokes + indicator labels (supports axisName.formatter / color / fontSize & per-indicator color)
        const Model axisNameM = rc.model
            ? (rc.model->has("axisName", true) ? rc.model->getModel("axisName") : rc.model->getModel("name"))
            : Model{};
        const bool showAxisName = axisNameM.getBool("show", true, true);
        const std::string axisNameFmt = axisNameM.getString("formatter", "", true);
        const zr::Color axisNameCol = axisNameM.getColor("color", true).value_or(labelCol);
        const float axisNameFs = axisNameM.getFloat("fontSize", 12.0f, true);

        for (std::size_t i = 0; i < n; ++i) {
            const float a = rc.indicatorAngle(i);
            const float ex = rc.cx + rc.radius * std::cos(a);
            const float ey = rc.cy + rc.radius * std::sin(a);
            auto* spoke = group->addNew<zr::Line>();
            spoke->x1 = rc.cx; spoke->y1 = rc.cy;
            spoke->x2 = ex; spoke->y2 = ey;
            spoke->silent = true; spoke->z = 1;
            spoke->style.stroke = zr::Paint::solid(splitCol);
            spoke->style.lineWidth = 1.0f;

            if (!showAxisName) continue;
            const float lx = rc.cx + (rc.radius + 16.0f) * std::cos(a);
            const float ly = rc.cy + (rc.radius + 16.0f) * std::sin(a);
            std::string indText = rc.indicators[i].name;
            if (!axisNameFmt.empty()) {
                indText = axisNameFmt;
                std::size_t pos = 0;
                while ((pos = indText.find("{value}", pos)) != std::string::npos) {
                    indText.replace(pos, 7, rc.indicators[i].name);
                    pos += rc.indicators[i].name.size();
                }
            }
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = std::move(indText);
            lbl->tx = lx; lbl->ty = ly;
            lbl->silent = true; lbl->z = 2;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = axisNameFs;
            const float ca = std::cos(a);
            lbl->style.textAlign = ca > 0.25f ? zr::TextAlign::Left
                                 : (ca < -0.25f ? zr::TextAlign::Right : zr::TextAlign::Center);
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = rc.indicators[i].color.value_or(axisNameCol);
            lbl->style.hasTextFill = true;
        }
    }
    ctx.storage.addRoot(group);
}

void renderGeoBase(RenderContext& ctx) {
    const auto& geos = ctx.coordMgr.geos();
    if (geos.empty()) return;

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-geo-base";
    group->z = 0;

    for (const auto& gc : geos) {
        if (!gc.model) continue; // Only render standalone geo component here; map series renders its own regions
        const auto is = gc.model->getModel("itemStyle");
        const zr::Color areaCol = is.getColor("areaColor", true)
            .value_or(util::parseColor("#eee").value());
        const zr::Color borderCol = is.getColor("borderColor", true)
            .value_or(ctx.ecModel.axisLineColor());
        const float borderW = is.getFloat("borderWidth", 0.8f, true);

        for (const auto& region : gc.regions) {
            for (const auto& pts : region.polygons) {
                auto* poly = group->addNew<zr::Polygon>();
                poly->points = pts;
                poly->silent = true;
                poly->z = 0;
                poly->style.fill = zr::Paint::solid(areaCol);
                poly->style.stroke = zr::Paint::solid(borderCol);
                poly->style.lineWidth = borderW;
            }
        }
    }
    if (group->childCount() > 0) ctx.storage.addRoot(group);
}


} // namespace gChart::component
