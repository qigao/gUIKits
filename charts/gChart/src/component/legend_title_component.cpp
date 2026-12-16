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

void collectLegendItems(RenderContext& ctx) {
    ctx.legendItems.clear();
    std::unordered_set<std::string> seen;

    auto addEntry = [&](const std::string& name, zr::Color color) {
        if (name.empty() || !seen.insert(name).second) return;
        ctx.legendItems.push_back({name, color, ctx.ecModel.isLegendSelected(name)});
    };

    // If legend.data is explicitly given, respect its order
    const auto legModel = ctx.ecModel.getComponent("legend", 0);
    if (legModel && legModel->has("data", true) && legModel->getRaw("data", true)->is_array()) {
        const auto& arr = *legModel->getRaw("data", true);
        for (std::size_t i = 0; i < arr.size(); ++i) {
            std::string name;
            if (arr[i].is_string()) name = arr[i].get<std::string>();
            else if (arr[i].is_object() && arr[i].contains("name")) name = arr[i].value("name", std::string{});
            if (name.empty()) continue;

            zr::Color col = ctx.ecModel.getPaletteColor(i);
            for (const auto& s : ctx.ecModel.series()) {
                if (s->name() == name) { col = s->data().seriesColor; break; }
                for (const auto& it : s->data().items()) {
                    if (it.name == name && it.visualColor) { col = *it.visualColor; break; }
                }
            }
            addEntry(name, col);
        }
        return;
    }

    for (const auto& s : ctx.ecModel.series()) {
        const auto& st = s->subType();
        if (st == "pie" || st == "pie3D" || st == "funnel" || st == "chord") {
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                addEntry(it.name, it.visualColor.value_or(ctx.ecModel.getPaletteColor(i)));
            }
        } else if (st == "themeRiver") {
            if (const auto* rawData = s->getRaw("data", true); rawData && rawData->is_array()) {
                std::size_t li = 0;
                for (const auto& row : *rawData) {
                    if (row.is_array() && row.size() >= 3 && row[2].is_string()) {
                        const auto& nm = row[2].get_ref<const std::string&>();
                        if (seen.find(nm) == seen.end()) {
                            addEntry(nm, ctx.ecModel.getPaletteColor(li++));
                        }
                    }
                }
            }
        } else if (st == "graph" && s->has("categories", true) && s->getRaw("categories", true)->is_array()) {
            const auto& cats = *s->getRaw("categories", true);
            for (std::size_t ci = 0; ci < cats.size(); ++ci) {
                if (!cats[ci].is_object()) continue;
                const std::string nm = cats[ci].value("name", std::string{});
                zr::Color col = ctx.ecModel.getPaletteColor(ci);
                if (cats[ci].contains("itemStyle") && cats[ci]["itemStyle"].is_object() &&
                    cats[ci]["itemStyle"].contains("color")) {
                    col = util::parseColor(cats[ci]["itemStyle"].value("color", std::string{})).value_or(col);
                }
                addEntry(nm, col);
            }
        } else if (st == "radar") {
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                const std::string nm = !it.name.empty() ? it.name : s->name();
                addEntry(nm, it.visualColor.value_or(ctx.ecModel.getPaletteColor(i)));
            }
        } else {
            if (s->has("name", true)) {
                addEntry(s->name(), s->data().seriesColor);
            } else if (s->colorBy() == "data") {
                for (const auto& it : s->data().items()) {
                    if (!it.name.empty()) addEntry(it.name, it.visualColor.value_or(s->data().seriesColor));
                }
            }
        }
    }
}

void renderTitle(RenderContext& ctx) {
    if (!ctx.showTitle) return;
    const auto& titles = ctx.ecModel.getComponents("title");
    auto group = std::make_shared<zr::Group>();
    group->id = "ec-title";
    group->z = 10;

    for (const auto& tm : titles) {
        if (!tm->getBool("show", true, true)) continue;
        const std::string text = tm->getString("text", "", true);
        const std::string subtext = tm->getString("subtext", "", true);
        if (text.empty() && subtext.empty()) continue;

        const auto ts = tm->getModel("textStyle");
        const auto sts = tm->getModel("subtextStyle");
        const float fontSize = ts.getFloat("fontSize", 18.0f, true);
        const float subFontSize = sts.getFloat("fontSize", 12.0f, true);
        const zr::Color titleColor = ts.getColor("color", true).value_or(ctx.ecModel.textColor());
        const zr::Color subColor = sts.getColor("color", true)
            .value_or(util::withAlpha(ctx.ecModel.textColor(), 0.65f));

        // Position (default top: 10, left: "center" or explicit)
        const std::string leftStr = tm->getString("left", "center", true);
        float tx = ctx.width * 0.5f;
        zr::TextAlign align = zr::TextAlign::Center;
        if (leftStr == "left") { tx = 16.0f; align = zr::TextAlign::Left; }
        else if (leftStr == "right") { tx = ctx.width - 16.0f; align = zr::TextAlign::Right; }
        else if (leftStr != "center" && tm->has("left", true)) {
            tx = static_cast<float>(util::parsePercent(*tm->getRaw("left", true), ctx.width, 16.0));
            align = zr::TextAlign::Left;
        }
        const float ty = tm->has("top", true)
            ? static_cast<float>(util::parsePercent(*tm->getRaw("top", true), ctx.height, 10.0))
            : 10.0f;

        if (!text.empty()) {
            zr::Style titleStyle;
            titleStyle.fontFamily = ts.getString("fontFamily", ctx.ecModel.fontFamily(), true);
            titleStyle.fontSize = fontSize;
            titleStyle.fontBold = ts.getString("fontWeight", "bold", true) != "normal";
            titleStyle.textAlign = align;
            titleStyle.textVerticalAlign = zr::TextVerticalAlign::Top;
            titleStyle.textFill = titleColor;
            titleStyle.hasTextFill = true;
            util::emitRichOrPlainText(*group, text, tx, ty, titleStyle, 10,
                                      ts.getRaw("rich", true), false);
        }
        if (!subtext.empty()) {
            auto* st = group->addNew<zr::Text>();
            st->text = subtext;
            st->tx = tx;
            st->ty = ty + fontSize + 5.0f;
            st->silent = true;
            st->z = 10;
            st->style.fontFamily = sts.getString("fontFamily", ctx.ecModel.fontFamily(), true);
            st->style.fontSize = subFontSize;
            st->style.textAlign = align;
            st->style.textVerticalAlign = zr::TextVerticalAlign::Top;
            st->style.textFill = subColor;
            st->style.hasTextFill = true;
        }
    }

    if (group->childCount() > 0) ctx.storage.addRoot(group);
}

void renderLegend(RenderContext& ctx) {
    if (!ctx.showLegend || ctx.legendItems.empty()) return;
    const auto legModel = ctx.ecModel.getComponent("legend", 0);
    if (!legModel || !legModel->getBool("show", true, true)) return;

    const auto ts = legModel->getModel("textStyle");
    const float fontSize = ts.getFloat("fontSize", 12.0f, true);
    const zr::Color labelColor = ts.getColor("color", true).value_or(ctx.ecModel.axisLabelColor());
    const std::string orient = legModel->getString("orient", "horizontal", true);
    const std::string iconShape = legModel->getString("icon", "roundRect", true);
    bool clickable = true;
    if (const auto* sm = legModel->getRaw("selectedMode", true); sm && sm->is_boolean() && !sm->get<bool>()) {
        clickable = false;
    }
    const float itemGap = legModel->getFloat("itemGap", 14.0f, true);
    const float iconW = legModel->getFloat("itemWidth", 14.0f, true);
    const float iconH = legModel->getFloat("itemHeight", 10.0f, true);

    const bool hasTitle = ctx.showTitle && !ctx.ecModel.getComponents("title").empty() &&
        ctx.ecModel.getComponent("title", 0)->getBool("show", true, true) &&
        !ctx.ecModel.getComponent("title", 0)->getString("text", "", true).empty();

    const float defaultTop = hasTitle ? 38.0f : 10.0f;
    float startY = defaultTop;
    if (legModel->has("top", true)) {
        const auto& tOpt = *legModel->getRaw("top", true);
        if (tOpt.is_string() && tOpt == "bottom") startY = ctx.height - 22.0f;
        else if (tOpt.is_string() && tOpt == "middle") startY = ctx.height * 0.5f;
        else startY = static_cast<float>(util::parsePercent(tOpt, ctx.height, defaultTop));
    } else if (legModel->has("bottom", true)) {
        const float b = static_cast<float>(util::parsePercent(*legModel->getRaw("bottom", true), ctx.height, 8.0));
        startY = ctx.height - b - iconH - 4.0f;
    }

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-legend";
    group->z = 10;

    auto addLegendIcon = [&](float ix, float iy, const zr::Color& col, const std::string& name) {
        if (auto sym = util::createSymbol(iconShape, ix + iconW * 0.5f, iy + iconH * 0.5f,
                                          iconW, iconH, col)) {
            sym->z = 10;
            sym->silent = !clickable;
            sym->ecData.isLegendItem = clickable;
            sym->ecData.legendName = name;
            group->add(std::move(sym));
        }
    };

    const std::string fmt = legModel->getString("formatter", "", true);
    auto formatLegendName = [&](const std::string& name) -> std::string {
        if (fmt.empty()) return name;
        std::string out = fmt;
        const std::string tok = "{name}";
        for (std::size_t pos = 0; (pos = out.find(tok, pos)) != std::string::npos; ) {
            out.replace(pos, tok.size(), name);
            pos += name.size();
        }
        return out;
    };

    if (orient == "vertical") {
        std::vector<std::string> displayNames;
        float maxW = 60.0f;
        for (const auto& item : ctx.legendItems) {
            displayNames.push_back(formatLegendName(item.name));
            const float w = iconW + 8.0f + static_cast<float>(displayNames.back().size()) * fontSize * 0.56f;
            if (w > maxW) maxW = w;
        }
        const float rowStep = fontSize + (std::max)(6.0f, itemGap * 0.65f);
        const float totalH = static_cast<float>(ctx.legendItems.size()) * rowStep;

        float x = 14.0f;
        if (legModel->has("right", true)) {
            x = ctx.width - static_cast<float>(util::parsePercent(*legModel->getRaw("right", true), ctx.width, 14.0)) - maxW;
        } else if (legModel->has("left", true)) {
            const auto& lOpt = *legModel->getRaw("left", true);
            if (lOpt.is_string() && lOpt == "right") x = ctx.width - maxW - 14.0f;
            else if (lOpt.is_string() && lOpt == "center") x = (ctx.width - maxW) * 0.5f;
            else if (lOpt.is_string() && lOpt == "left") x = 14.0f;
            else x = static_cast<float>(util::parsePercent(lOpt, ctx.width, 14.0));
        }

        float y = startY;
        if (legModel->has("top", true) && legModel->getString("top", "", true) == "middle") {
            y = (std::max)(8.0f, (ctx.height - totalH) * 0.5f);
        } else if (legModel->has("bottom", true)) {
            const float b = static_cast<float>(util::parsePercent(*legModel->getRaw("bottom", true), ctx.height, 8.0));
            y = (std::max)(8.0f, ctx.height - b - totalH);
        }

        for (std::size_t i = 0; i < ctx.legendItems.size(); ++i) {
            const auto& item = ctx.legendItems[i];
            const zr::Color col = item.selected ? item.color : zr::Color(0.75f, 0.76f, 0.78f, 1.0f);
            addLegendIcon(x, y + 1.0f, col, item.name);

            auto* lbl = group->addNew<zr::Text>();
            lbl->text = displayNames[i];
            lbl->tx = x + iconW + 6.0f;
            lbl->ty = y + iconH * 0.5f;
            lbl->z = 10;
            lbl->silent = !clickable;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = fontSize;
            lbl->style.textAlign = zr::TextAlign::Left;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = item.selected ? labelColor : zr::Color(0.68f, 0.70f, 0.72f, 1.0f);
            lbl->style.hasTextFill = true;
            lbl->ecData.isLegendItem = clickable;
            lbl->ecData.legendName = item.name;

            y += rowStep;
        }
    } else {
        // Horizontal layout (supports type: "scroll" pagination and formatter: "{name}")
        const bool scrollMode = legModel->getString("type", "plain", true) == "scroll";

        std::vector<std::string> displayNames;
        std::vector<float> itemWidths;
        float totalW = 0.0f;
        for (std::size_t i = 0; i < ctx.legendItems.size(); ++i) {
            displayNames.push_back(formatLegendName(ctx.legendItems[i].name));
            const float w = iconW + 6.0f + static_cast<float>(displayNames.back().size()) * fontSize * 0.56f;
            itemWidths.push_back(w);
            totalW += w + (i + 1 < ctx.legendItems.size() ? itemGap : 0.0f);
        }

        const float pagerReserve = 76.0f;
        const float maxRowW = (std::max)(80.0f, ctx.width - 28.0f - (scrollMode ? pagerReserve : 0.0f));
        const bool needPager = scrollMode && totalW > maxRowW && ctx.legendItems.size() > 1;

        std::size_t startIdx = 0;
        std::size_t endIdx = ctx.legendItems.size();
        int pageIdx = 0;
        int totalPages = 1;

        if (needPager) {
            // Partition items into pages that fit within maxRowW
            std::vector<std::pair<std::size_t, std::size_t>> pages;
            std::size_t cur = 0;
            while (cur < ctx.legendItems.size()) {
                std::size_t next = cur + 1;
                float used = itemWidths[cur];
                while (next < ctx.legendItems.size() && used + itemGap + itemWidths[next] <= maxRowW) {
                    used += itemGap + itemWidths[next];
                    ++next;
                }
                pages.push_back({cur, next});
                cur = next;
            }
            totalPages = (std::max)(1, static_cast<int>(pages.size()));
            const int reqIdx = ctx.ecModel.legendScrollIndex();
            // Find page containing reqIdx (or clamp page)
            pageIdx = std::clamp(reqIdx, 0, totalPages - 1);
            startIdx = pages[static_cast<std::size_t>(pageIdx)].first;
            endIdx = pages[static_cast<std::size_t>(pageIdx)].second;

            // Recalculate page width
            totalW = 0.0f;
            for (std::size_t i = startIdx; i < endIdx; ++i) {
                totalW += itemWidths[i] + (i + 1 < endIdx ? itemGap : 0.0f);
            }
        }

        float x = needPager ? 14.0f : (std::max)(12.0f, (ctx.width - totalW) * 0.5f);
        if (!needPager && legModel->has("left", true)) {
            const auto& lOpt = *legModel->getRaw("left", true);
            if (lOpt.is_string() && lOpt == "left") x = 16.0f;
            else if (lOpt.is_string() && lOpt == "right") x = (std::max)(12.0f, ctx.width - totalW - 16.0f);
            else if (!(lOpt.is_string() && lOpt == "center")) {
                x = static_cast<float>(util::parsePercent(lOpt, ctx.width, x));
            }
        }

        for (std::size_t i = startIdx; i < endIdx; ++i) {
            const auto& item = ctx.legendItems[i];
            const zr::Color col = item.selected ? item.color : zr::Color(0.75f, 0.76f, 0.78f, 1.0f);
            addLegendIcon(x, startY + 2.0f, col, item.name);

            auto* lbl = group->addNew<zr::Text>();
            lbl->text = displayNames[i];
            lbl->tx = x + iconW + 6.0f;
            lbl->ty = startY + iconH * 0.5f + 2.0f;
            lbl->z = 10;
            lbl->silent = !clickable;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = fontSize;
            lbl->style.textAlign = zr::TextAlign::Left;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = item.selected ? labelColor : zr::Color(0.68f, 0.70f, 0.72f, 1.0f);
            lbl->style.hasTextFill = true;
            lbl->ecData.isLegendItem = clickable;
            lbl->ecData.legendName = item.name;

            x += itemWidths[i] + itemGap;
        }

        if (needPager) {
            const float px = ctx.width - 68.0f;
            const float py = startY + iconH * 0.5f + 2.0f;
            auto addPagerBtn = [&](float bx, const std::string& sym, int delta, bool enabled) {
                auto* b = group->addNew<zr::Rect>();
                b->rx = bx; b->ry = startY; b->width = 16.0f; b->height = 15.0f;
                b->setRadius(3.0f); b->z = 11;
                b->style.fill = zr::Paint::solid(util::withAlpha(ctx.ecModel.splitLineColor(), 0.35f));
                b->ecData.isLegendScrollBtn = enabled;
                b->ecData.legendScrollDelta = delta;

                auto* t = group->addNew<zr::Text>();
                t->text = sym;
                t->tx = bx + 8.0f; t->ty = py;
                t->silent = true; t->z = 12;
                t->style.fontFamily = ctx.ecModel.fontFamily();
                t->style.fontSize = 10.0f;
                t->style.textAlign = zr::TextAlign::Center;
                t->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                t->style.textFill = enabled ? labelColor : zr::Color(0.70f, 0.72f, 0.74f, 1.0f);
                t->style.hasTextFill = true;
            };
            addPagerBtn(px, "<", -1, pageIdx > 0);
            auto* pageTxt = group->addNew<zr::Text>();
            pageTxt->text = std::to_string(pageIdx + 1) + "/" + std::to_string(totalPages);
            pageTxt->tx = px + 32.0f; pageTxt->ty = py;
            pageTxt->silent = true; pageTxt->z = 12;
            pageTxt->style.fontFamily = ctx.ecModel.fontFamily();
            pageTxt->style.fontSize = 10.5f;
            pageTxt->style.textAlign = zr::TextAlign::Center;
            pageTxt->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            pageTxt->style.textFill = labelColor;
            pageTxt->style.hasTextFill = true;
            addPagerBtn(px + 48.0f, ">", +1, pageIdx + 1 < totalPages);
        }
    }

    ctx.storage.addRoot(group);
}


} // namespace gChart::component
