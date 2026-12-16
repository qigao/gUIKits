#include "gChart/util/symbol.h"
#include "gChart/util/color.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace gChart::util {

zr::BoundingRect computeSvgPathBounds(std::string_view d) {
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    bool hasAny = false;
    auto expand = [&](float px, float py) {
        if (!std::isfinite(px) || !std::isfinite(py)) return;
        minX = (std::min)(minX, px);
        minY = (std::min)(minY, py);
        maxX = (std::max)(maxX, px);
        maxY = (std::max)(maxY, py);
        hasAny = true;
    };

    std::size_t i = 0;
    const std::size_t n = d.size();
    auto skipWsComma = [&]() {
        while (i < n && (std::isspace(static_cast<unsigned char>(d[i])) || d[i] == ',')) ++i;
    };
    auto nextNumber = [&](float& out) -> bool {
        skipWsComma();
        if (i >= n) return false;
        const char c = d[i];
        if (!std::isdigit(static_cast<unsigned char>(c)) && c != '+' && c != '-' && c != '.') {
            return false;
        }
        const std::size_t start = i;
        if (d[i] == '+' || d[i] == '-') ++i;
        while (i < n && std::isdigit(static_cast<unsigned char>(d[i]))) ++i;
        if (i < n && d[i] == '.') {
            ++i;
            while (i < n && std::isdigit(static_cast<unsigned char>(d[i]))) ++i;
        }
        if (i < n && (d[i] == 'e' || d[i] == 'E')) {
            ++i;
            if (i < n && (d[i] == '+' || d[i] == '-')) ++i;
            while (i < n && std::isdigit(static_cast<unsigned char>(d[i]))) ++i;
        }
        if (i == start) return false;
        std::string token(d.substr(start, i - start));
        out = std::strtof(token.c_str(), nullptr);
        return true;
    };

    char cmd = 0;
    float cx = 0.0f, cy = 0.0f;
    float sx = 0.0f, sy = 0.0f;

    while (i < n) {
        skipWsComma();
        if (i >= n) break;
        if (std::isalpha(static_cast<unsigned char>(d[i]))) {
            cmd = d[i++];
        } else if (cmd == 0) {
            ++i;
            continue;
        }

        const bool rel = std::islower(static_cast<unsigned char>(cmd)) != 0;
        const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));

        if (up == 'Z') {
            cx = sx;
            cy = sy;
            cmd = 0;
            continue;
        }

        if (up == 'M' || up == 'L' || up == 'T') {
            float x = 0.0f, y = 0.0f;
            if (!nextNumber(x) || !nextNumber(y)) { cmd = 0; continue; }
            cx = rel ? cx + x : x;
            cy = rel ? cy + y : y;
            if (up == 'M') {
                sx = cx; sy = cy;
                cmd = rel ? 'l' : 'L';
            }
            expand(cx, cy);
        } else if (up == 'H') {
            float x = 0.0f;
            if (!nextNumber(x)) { cmd = 0; continue; }
            cx = rel ? cx + x : x;
            expand(cx, cy);
        } else if (up == 'V') {
            float y = 0.0f;
            if (!nextNumber(y)) { cmd = 0; continue; }
            cy = rel ? cy + y : y;
            expand(cx, cy);
        } else if (up == 'C') {
            float x1, y1, x2, y2, x, y;
            if (!nextNumber(x1) || !nextNumber(y1) || !nextNumber(x2) || !nextNumber(y2) ||
                !nextNumber(x) || !nextNumber(y)) { cmd = 0; continue; }
            expand(rel ? cx + x1 : x1, rel ? cy + y1 : y1);
            expand(rel ? cx + x2 : x2, rel ? cy + y2 : y2);
            cx = rel ? cx + x : x;
            cy = rel ? cy + y : y;
            expand(cx, cy);
        } else if (up == 'S' || up == 'Q') {
            float x1, y1, x, y;
            if (!nextNumber(x1) || !nextNumber(y1) || !nextNumber(x) || !nextNumber(y)) {
                cmd = 0; continue;
            }
            expand(rel ? cx + x1 : x1, rel ? cy + y1 : y1);
            cx = rel ? cx + x : x;
            cy = rel ? cy + y : y;
            expand(cx, cy);
        } else if (up == 'A') {
            float rx, ry, rot, largeArc, sweep, x, y;
            if (!nextNumber(rx) || !nextNumber(ry) || !nextNumber(rot) ||
                !nextNumber(largeArc) || !nextNumber(sweep) ||
                !nextNumber(x) || !nextNumber(y)) { cmd = 0; continue; }
            const float nx = rel ? cx + x : x;
            const float ny = rel ? cy + y : y;
            expand(cx, cy);
            expand(nx, ny);
            // Conservative arc envelope
            const float mx = (cx + nx) * 0.5f;
            const float my = (cy + ny) * 0.5f;
            expand(mx - std::abs(rx) * 0.5f, my - std::abs(ry) * 0.5f);
            expand(mx + std::abs(rx) * 0.5f, my + std::abs(ry) * 0.5f);
            cx = nx;
            cy = ny;
        } else {
            cmd = 0;
        }
    }

    if (!hasAny) return {0.0f, 0.0f, 0.0f, 0.0f};
    return {minX, minY, (std::max)(1e-3f, maxX - minX), (std::max)(1e-3f, maxY - minY)};
}

std::shared_ptr<zr::Displayable> createSymbol(std::string_view symbolType,
                                              float x,
                                              float y,
                                              float width,
                                              float height,
                                              const zr::Color& color,
                                              const zr::Style* styleOverride) {
    if (symbolType == "none" || width <= 0.0f || height <= 0.0f) {
        return nullptr;
    }

    if (symbolType.rfind("image://", 0) == 0) {
        auto img = std::make_shared<zr::Image>();
        img->src = std::string(symbolType.substr(8));
        img->ix = x - width * 0.5f;
        img->iy = y - height * 0.5f;
        img->width = width;
        img->height = height;
        if (styleOverride) img->style = *styleOverride;
        return img;
    }

    if (symbolType.rfind("path://", 0) == 0) {
        auto path = std::make_shared<zr::Path>();
        path->d = std::string(symbolType.substr(7));
        const zr::BoundingRect rawBounds = computeSvgPathBounds(path->d);
        path->bounds = rawBounds.empty() ? zr::BoundingRect{0.0f, 0.0f, 1.0f, 1.0f} : rawBounds;
        const float sx = path->bounds.width > 1e-4f ? (width / path->bounds.width) : 1.0f;
        const float sy = path->bounds.height > 1e-4f ? (height / path->bounds.height) : 1.0f;
        const float s = (std::min)(sx, sy);
        path->scaleX = s;
        path->scaleY = s;
        path->x = x - path->bounds.cx() * s;
        path->y = y - path->bounds.cy() * s;
        path->style.fill = zr::Paint::solid(color);
        if (styleOverride) {
            if (styleOverride->hasFill()) path->style.fill = styleOverride->fill;
            if (styleOverride->hasStroke()) {
                path->style.stroke = styleOverride->stroke;
                path->style.lineWidth = styleOverride->lineWidth;
            }
            path->style.opacity = styleOverride->opacity;
        }
        return path;
    }

    const float r = (std::min)(width, height) * 0.5f;
    std::shared_ptr<zr::Displayable> el;

    if (symbolType == "rect" || symbolType == "roundRect") {
        auto rect = std::make_shared<zr::Rect>();
        rect->rx = x - width * 0.5f;
        rect->ry = y - height * 0.5f;
        rect->width = width;
        rect->height = height;
        if (symbolType == "roundRect") rect->setRadius((std::min)(width, height) * 0.25f);
        rect->style.fill = zr::Paint::solid(color);
        el = rect;
    } else if (symbolType == "triangle") {
        auto poly = std::make_shared<zr::Polygon>();
        poly->points = {
            {x, y - height * 0.5f},
            {x + width * 0.5f, y + height * 0.5f},
            {x - width * 0.5f, y + height * 0.5f}
        };
        poly->style.fill = zr::Paint::solid(color);
        el = poly;
    } else if (symbolType == "diamond") {
        auto poly = std::make_shared<zr::Polygon>();
        poly->points = {
            {x, y - height * 0.5f},
            {x + width * 0.5f, y},
            {x, y + height * 0.5f},
            {x - width * 0.5f, y}
        };
        poly->style.fill = zr::Paint::solid(color);
        el = poly;
    } else if (symbolType == "arrow") {
        auto poly = std::make_shared<zr::Polygon>();
        poly->points = {
            {x, y - height * 0.5f},
            {x + width * 0.45f, y + height * 0.5f},
            {x, y + height * 0.2f},
            {x - width * 0.45f, y + height * 0.5f}
        };
        poly->style.fill = zr::Paint::solid(color);
        el = poly;
    } else if (symbolType == "pin") {
        auto circle = std::make_shared<zr::Circle>();
        circle->cx = x;
        circle->cy = y - r * 0.35f;
        circle->r = r;
        circle->style.fill = zr::Paint::solid(color);
        el = circle;
    } else if (symbolType == "emptyCircle") {
        auto circle = std::make_shared<zr::Circle>();
        circle->cx = x;
        circle->cy = y;
        circle->r = r;
        circle->style.fill = zr::Paint::solid(zr::Color::White);
        circle->style.stroke = zr::Paint::solid(color);
        circle->style.lineWidth = 1.8f;
        el = circle;
    } else {
        // Default: "circle"
        auto circle = std::make_shared<zr::Circle>();
        circle->cx = x;
        circle->cy = y;
        circle->r = r;
        circle->style.fill = zr::Paint::solid(color);
        el = circle;
    }

    if (styleOverride && el) {
        if (styleOverride->hasFill()) el->style.fill = styleOverride->fill;
        if (styleOverride->hasStroke()) {
            el->style.stroke = styleOverride->stroke;
            el->style.lineWidth = styleOverride->lineWidth;
        }
        el->style.opacity = styleOverride->opacity;
    }
    return el;
}

void emitDecalOverlay(zr::Group& group,
                      const zr::BoundingRect& rect,
                      int patternIndex,
                      const zr::Color& patternColor,
                      int z,
                      const Option* decalOpt) {
    if (rect.width <= 3.0f || rect.height <= 3.0f) return;

    zr::Color col = util::withAlpha(patternColor, 0.28f);
    std::string symbol = "rect";
    float step = 8.0f;
    int kind = patternIndex % 4;
    if (decalOpt && decalOpt->is_object()) {
        if (decalOpt->contains("color") && (*decalOpt)["color"].is_string()) {
            col = util::parseColor((*decalOpt)["color"].get_ref<const std::string&>()).value_or(col);
        }
        symbol = decalOpt->value("symbol", symbol);
        if (symbol == "circle") kind = 2;
        else if (symbol == "triangle" || symbol == "diamond") kind = 3;
        if (decalOpt->contains("dashArrayX") && (*decalOpt)["dashArrayX"].is_number()) {
            step = (std::max)(4.0f, (*decalOpt)["dashArrayX"].get<float>());
        }
    }

    auto sub = std::make_shared<zr::Group>();
    sub->clipRect = rect;
    sub->silent = true;
    sub->z = z;

    if (kind == 0 || kind == 1) {
        // Diagonal hatch (forward or reverse)
        const float diag = rect.width + rect.height;
        for (float d = -rect.height; d <= diag; d += step) {
            auto* ln = sub->addNew<zr::Line>();
            if (kind == 0) {
                ln->x1 = rect.x + d;
                ln->y1 = rect.y;
                ln->x2 = rect.x + d - rect.height;
                ln->y2 = rect.bottom();
            } else {
                ln->x1 = rect.x + d;
                ln->y1 = rect.bottom();
                ln->x2 = rect.x + d - rect.height;
                ln->y2 = rect.y;
            }
            ln->silent = true;
            ln->z = z;
            ln->style.stroke = zr::Paint::solid(col);
            ln->style.lineWidth = 1.4f;
        }
    } else if (kind == 2) {
        // Polka dots
        for (float py = rect.y + step * 0.5f; py < rect.bottom(); py += step) {
            for (float px = rect.x + step * 0.5f; px < rect.right(); px += step) {
                auto* dot = sub->addNew<zr::Circle>();
                dot->cx = px;
                dot->cy = py;
                dot->r = 1.6f;
                dot->silent = true;
                dot->z = z;
                dot->style.fill = zr::Paint::solid(col);
            }
        }
    } else {
        // Crosshatch grid
        for (float px = rect.x + step; px < rect.right(); px += step) {
            auto* ln = sub->addNew<zr::Line>();
            ln->x1 = px; ln->y1 = rect.y; ln->x2 = px; ln->y2 = rect.bottom();
            ln->silent = true; ln->z = z;
            ln->style.stroke = zr::Paint::solid(col);
            ln->style.lineWidth = 1.0f;
        }
        for (float py = rect.y + step; py < rect.bottom(); py += step) {
            auto* ln = sub->addNew<zr::Line>();
            ln->x1 = rect.x; ln->y1 = py; ln->x2 = rect.right(); ln->y2 = py;
            ln->silent = true; ln->z = z;
            ln->style.stroke = zr::Paint::solid(col);
            ln->style.lineWidth = 1.0f;
        }
    }

    group.add(sub);
}

void emitRichOrPlainText(zr::Group& group,
                         const std::string& rawText,
                         float x,
                         float y,
                         const zr::Style& baseStyle,
                         int z,
                         const Option* richOpt,
                         bool markAsSeriesLabel) {
    if (rawText.empty()) return;

    struct RichSpan {
        std::string styleName;
        std::string text;
        zr::Style style;
        std::optional<zr::Color> bgColor;
        float borderRadius = 0.0f;
        float padH = 0.0f;
        float padV = 0.0f;
        float width = 0.0f;
    };

    const bool hasRichSyntax = rawText.find('{') != std::string::npos &&
                               rawText.find('|') != std::string::npos &&
                               rawText.find('}') != std::string::npos;
    if (!hasRichSyntax || !richOpt || !richOpt->is_object()) {
        auto* txt = group.addNew<zr::Text>();
        txt->text = rawText;
        txt->tx = x;
        txt->ty = y;
        txt->silent = true;
        txt->z = z;
        txt->style = baseStyle;
        txt->ecData.isSeriesLabel = markAsSeriesLabel;
        return;
    }

    // Parse `{styleName|content}` spans (split by '\n' into lines)
    std::vector<std::vector<RichSpan>> lines;
    lines.emplace_back();
    std::size_t pos = 0;
    auto pushSegment = [&](const std::string& styleName, const std::string& content) {
        std::size_t start = 0;
        while (start <= content.size()) {
            const auto nl = content.find('\n', start);
            const std::string part = (nl == std::string::npos)
                ? content.substr(start)
                : content.substr(start, nl - start);
            if (!part.empty()) {
                RichSpan sp;
                sp.styleName = styleName;
                sp.text = part;
                sp.style = baseStyle;
                if (!styleName.empty() && richOpt->contains(styleName) && (*richOpt)[styleName].is_object()) {
                    const auto& so = (*richOpt)[styleName];
                    if (so.contains("color") && so["color"].is_string()) {
                        if (auto c = util::parseColor(so["color"].get_ref<const std::string&>())) {
                            sp.style.textFill = *c;
                            sp.style.hasTextFill = true;
                        }
                    }
                    if (so.contains("fontSize") && so["fontSize"].is_number()) {
                        sp.style.fontSize = so["fontSize"].get<float>();
                    }
                    if (so.contains("fontWeight")) {
                        if (so["fontWeight"].is_string()) {
                            const auto& fw = so["fontWeight"].get_ref<const std::string&>();
                            sp.style.fontBold = (fw == "bold" || fw == "bolder");
                        } else if (so["fontWeight"].is_number()) {
                            sp.style.fontBold = so["fontWeight"].get<int>() >= 600;
                        }
                    }
                    if (so.contains("backgroundColor") && so["backgroundColor"].is_string()) {
                        sp.bgColor = util::parseColor(so["backgroundColor"].get_ref<const std::string&>());
                    }
                    if (so.contains("borderRadius") && so["borderRadius"].is_number()) {
                        sp.borderRadius = so["borderRadius"].get<float>();
                    }
                    if (so.contains("padding")) {
                        if (so["padding"].is_number()) {
                            sp.padH = sp.padV = so["padding"].get<float>();
                        } else if (so["padding"].is_array() && so["padding"].size() >= 2) {
                            sp.padV = so["padding"][0].get<float>();
                            sp.padH = so["padding"][1].get<float>();
                        }
                    }
                }
                sp.width = static_cast<float>(sp.text.size()) * sp.style.fontSize * 0.56f + sp.padH * 2.0f;
                lines.back().push_back(std::move(sp));
            }
            if (nl == std::string::npos) break;
            lines.emplace_back();
            start = nl + 1;
        }
    };

    while (pos < rawText.size()) {
        const auto open = rawText.find('{', pos);
        if (open == std::string::npos) {
            pushSegment("", rawText.substr(pos));
            break;
        }
        if (open > pos) pushSegment("", rawText.substr(pos, open - pos));
        const auto bar = rawText.find('|', open + 1);
        const auto close = rawText.find('}', open + 1);
        if (bar != std::string::npos && close != std::string::npos && bar < close) {
            pushSegment(rawText.substr(open + 1, bar - open - 1),
                        rawText.substr(bar + 1, close - bar - 1));
            pos = close + 1;
        } else {
            pushSegment("", rawText.substr(open, 1));
            pos = open + 1;
        }
    }

    const float lineStep = baseStyle.fontSize * 1.35f;
    const float totalH = static_cast<float>(lines.size()) * lineStep;
    float curY = y;
    if (baseStyle.textVerticalAlign == zr::TextVerticalAlign::Middle) curY -= totalH * 0.5f;
    else if (baseStyle.textVerticalAlign == zr::TextVerticalAlign::Bottom) curY -= totalH;

    for (const auto& line : lines) {
        float lineW = 0.0f;
        float maxFs = baseStyle.fontSize;
        for (const auto& sp : line) {
            lineW += sp.width;
            maxFs = (std::max)(maxFs, sp.style.fontSize);
        }
        float curX = x;
        if (baseStyle.textAlign == zr::TextAlign::Center) curX -= lineW * 0.5f;
        else if (baseStyle.textAlign == zr::TextAlign::Right) curX -= lineW;

        for (const auto& sp : line) {
            if (sp.bgColor) {
                auto* bg = group.addNew<zr::Rect>();
                bg->rx = curX;
                bg->ry = curY;
                bg->width = sp.width;
                bg->height = sp.style.fontSize * 1.25f + sp.padV * 2.0f;
                bg->setRadius(sp.borderRadius);
                bg->silent = true;
                bg->z = z;
                bg->style.fill = zr::Paint::solid(*sp.bgColor);
            }
            auto* txt = group.addNew<zr::Text>();
            txt->text = sp.text;
            txt->tx = curX + sp.padH;
            txt->ty = curY + sp.padV + (maxFs - sp.style.fontSize) * 0.5f;
            txt->silent = true;
            txt->z = z + 1;
            txt->style = sp.style;
            txt->style.textAlign = zr::TextAlign::Left;
            txt->style.textVerticalAlign = zr::TextVerticalAlign::Top;
            txt->ecData.isSeriesLabel = markAsSeriesLabel;
            curX += sp.width;
        }
        curY += (std::max)(lineStep, maxFs * 1.35f);
    }
}

} // namespace gChart::util
