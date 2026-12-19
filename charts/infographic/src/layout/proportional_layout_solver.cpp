#include <infographic/ir/scene_ir.h>

#include <algorithm>
#include <cmath>
#include <sstream>

namespace flex::modules::infographic {
namespace {

constexpr float tau = 6.28318530718f;

void arc(Path2D& path, float x, float y, float radius, float start, float end, bool first) {
    const int count = std::max(1, static_cast<int>(std::ceil(std::abs(end - start) * 16)));
    for (int j = 0; j <= count; ++j) {
        const float angle = start + (end - start) * j / count;
        const float px = x + radius * std::cos(angle);
        const float py = y + radius * std::sin(angle);
        if (first && !j) path.move_to(px, py);
        else path.line_to(px, py);
    }
}

} // namespace

InfographicSceneIR build_proportional_scene(const UnifiedInfographic& model,
                                            const TemplateDescriptor& desc,
                                            const Theme& theme,
                                            const TextMeasurer& measurer,
                                            float width, bool show_title) {
    InfographicSceneIR scene;
    const bool dark = theme.preset == "dark";
    if (dark) scene.background = ColorRGBA::from_hex("#171924");
    const auto ink = ColorRGBA::from_hex(dark ? "#f9fafb" : "#1f2937");
    const auto palette = theme.palette.empty() ? Theme::default_theme().palette : theme.palette;
    const float top = emit_scene_title_header(scene, model, theme, measurer, width, show_title);
    const float w = scene.width - 56;
    const float cx = scene.width / 2;
    const auto layout = desc.layout;
    const auto count = model.items.size();
    scene.height = top + 28;
    if (!count) return scene;

    double peak = 0;
    for (const auto& item : model.items) peak = std::max(peak, std::abs(item->value.value_or(1)));
    if (!peak) peak = 1;
    double total = 0;
    for (const auto& item : model.items) total += std::abs(item->value.value_or(1)) / peak;
    const bool radial = layout == LayoutType::Pie || layout == LayoutType::Sector ||
                        layout == LayoutType::Circular;
    const bool funnel = layout == LayoutType::Funnel || layout == LayoutType::Pyramid;
    const float radius = std::min(155.0f, w / 2);
    const float bottom = top + 228;
    const float step = w / count;
    float angle = -tau / 4;
    float cursor = radial ? top + radius * 2 + 20 : top;
    if (layout == LayoutType::Line || layout == LayoutType::Bar) cursor = bottom + 16;
    float word_x = 28, row_height = 0;
    ScenePath line;
    line.stroke = StrokeSpec{ColorRGBA::from_hex("#3b82f6"), 2.5f};

    for (std::size_t j = 0; j < count; ++j) {
        const auto& item = *model.items[j];
        const auto color = palette.empty() ? ColorRGBA::from_hex("#3b82f6")
                                          : ColorRGBA::from_hex(palette[j % palette.size()]);
        const double value = item.value.value_or(1);
        const float scale = static_cast<float>(value / peak);
        std::ostringstream formatted;
        if (item.value) formatted << value;
        std::string label = item.label;
        if (item.value && layout != LayoutType::Wordcloud) label += "  " + formatted.str();
        if (item.desc) label += "\n" + *item.desc;
        TextStyle style{14, 1.35f, true};
        if (layout == LayoutType::Wordcloud) {
            style.font_size = 14 + std::abs(scale) * 28;
            auto text = measurer.layout_paragraph(label, style, w);
            if (word_x + text.max_line_width > scene.width - 28) {
                cursor += row_height + 10;
                word_x = 28;
                row_height = 0;
            }
            row_height = std::max(row_height, text.total_height);
            scene.hit_regions.push_back({j, word_x, cursor, text.max_line_width, text.total_height,
                                          item.label, formatted.str()});
            scene.nodes.push_back(SceneText{word_x, cursor, text, style, color});
            word_x += text.max_line_width + 16;
            continue;
        }
        if (radial) {
            const float sweep = total ? tau * static_cast<float>(std::abs(value / peak) / total)
                                      : tau / count;
            const float inner = desc.is_donut || layout == LayoutType::Circular ? radius * 0.6f : 0;
            ScenePath sector;
            arc(sector.path, cx, top + radius, radius, angle, angle + sweep, true);
            if (inner > 0) arc(sector.path, cx, top + radius, inner, angle + sweep, angle, false);
            else sector.path.line_to(cx, top + radius);
            sector.path.close();
            sector.fill = SolidFill{color};
            if (sweep > 0) scene.nodes.push_back(std::move(sector));
            angle += sweep;
        } else if (layout == LayoutType::Bar || layout == LayoutType::Line) {
            const float x = 28 + step * (j + 0.5f);
            const float zero = top + 114;
            const float y = zero - scale * 110;
            if (layout == LayoutType::Line) {
                if (j) line.path.line_to(x, y);
                else line.path.move_to(x, y);
            }
            const bool bar = layout == LayoutType::Bar;
            const float size = bar ? step * 0.68f : 8;
            SceneRect mark{x - size / 2, bar ? std::min(y, zero) : y - 4,
                           size, bar ? std::abs(y - zero) : 8};
            mark.fill = SolidFill{color};
            scene.nodes.push_back(mark);
        }
        auto text = measurer.layout_paragraph(label, style, funnel ? w * 0.34f : w - 30);
        const float height = text.total_height + 16;
        if (funnel) {
            auto half = [&](std::size_t index) {
                const float t = static_cast<float>(index) / count;
                return w * (0.20f + 0.30f * (layout == LayoutType::Pyramid ? t : 1 - t));
            };
            ScenePath band;
            band.path.move_to(cx - half(j), cursor);
            band.path.line_to(cx + half(j), cursor);
            band.path.line_to(cx + half(j + 1), cursor + height);
            band.path.line_to(cx - half(j + 1), cursor + height);
            band.path.close();
            band.fill = SolidFill{{color.r, color.g, color.b, 0.32f}};
            scene.nodes.push_back(std::move(band));
        } else {
            SceneRect swatch{28, cursor + 10, 14, 14};
            swatch.fill = SolidFill{color};
            scene.nodes.push_back(swatch);
        }
        scene.nodes.push_back(SceneText{funnel ? cx : 52, cursor + 8, text, style, ink,
            funnel ? SceneTextAlign::Center : SceneTextAlign::Left});
        scene.hit_regions.push_back({j, 28, cursor, w, height, item.label, formatted.str()});
        cursor += height + 4;
    }
    if (layout == LayoutType::Line && count > 1) scene.nodes.push_back(std::move(line));
    scene.height = cursor + row_height + 28;
    return scene;
}

} // namespace flex::modules::infographic
