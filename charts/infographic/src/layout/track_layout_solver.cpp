#include <infographic/ir/scene_ir.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace flex::modules::infographic {

namespace {

void append_details(std::ostringstream& text, const DataItem& item, std::size_t depth) {
    if (depth && text.tellp() > 0) text << '\n';
    if (depth) text << std::string(depth - 1, ' ') << "- " << item.label;
    if (item.value) text << (depth ? " " : "") << *item.value;
    if (item.time) text << (text.tellp() > 0 ? " " : "") << *item.time;
    if (item.desc && !item.desc->empty()) {
        if (text.tellp() > 0) text << (depth ? " - " : "\n");
        text << *item.desc;
    }
    for (const auto& child : item.children) append_details(text, *child, depth + 1);
}

int hex_nibble(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return 0;
}

ColorRGBA pick_palette_color(const Theme& theme, std::size_t idx, float alpha = 1.0f) noexcept {
    static constexpr std::string_view kDefaultPalette[] = {
        "#3b82f6", "#8b5cf6", "#10b981", "#f59e0b", "#ef4444", "#06b6d4"
    };
    if (!theme.palette.empty()) {
        return ColorRGBA::from_hex(theme.palette[idx % theme.palette.size()], alpha);
    }
    return ColorRGBA::from_hex(kDefaultPalette[idx % std::size(kDefaultPalette)], alpha);
}

} // namespace

ColorRGBA ColorRGBA::from_hex(std::string_view hex, float alpha_mul) noexcept {
    if (!hex.empty() && hex.front() == '#') hex.remove_prefix(1);
    if (hex.size() == 3 || hex.size() == 4) {
        const float r = static_cast<float>(hex_nibble(hex[0]) * 17) / 255.0f;
        const float g = static_cast<float>(hex_nibble(hex[1]) * 17) / 255.0f;
        const float b = static_cast<float>(hex_nibble(hex[2]) * 17) / 255.0f;
        const float a = (hex.size() == 4) ? (static_cast<float>(hex_nibble(hex[3]) * 17) / 255.0f) : 1.0f;
        return {r, g, b, a * alpha_mul};
    }
    if (hex.size() == 6 || hex.size() == 8) {
        const float r = static_cast<float>((hex_nibble(hex[0]) << 4) | hex_nibble(hex[1])) / 255.0f;
        const float g = static_cast<float>((hex_nibble(hex[2]) << 4) | hex_nibble(hex[3])) / 255.0f;
        const float b = static_cast<float>((hex_nibble(hex[4]) << 4) | hex_nibble(hex[5])) / 255.0f;
        const float a = (hex.size() == 8)
            ? (static_cast<float>((hex_nibble(hex[6]) << 4) | hex_nibble(hex[7])) / 255.0f)
            : 1.0f;
        return {r, g, b, a * alpha_mul};
    }
    return {0.23f, 0.51f, 0.96f, alpha_mul};
}

float emit_scene_title_header(InfographicSceneIR& scene,
                              const UnifiedInfographic& model,
                              const Theme& theme,
                              const TextMeasurer& measurer,
                              float canvas_width, bool show_title)
{
    scene.width = std::max(canvas_width, 320.0f);
    const bool is_dark = (theme.preset == "dark");
    const float outer_pad = 28.0f;
    const float content_w = scene.width - 2.0f * outer_pad;
    float cursor_y = outer_pad;

    if (show_title && model.title && !model.title->empty()) {
        TextStyle ts{22.0f, 1.35f, true};
        auto blk = measurer.layout_paragraph(*model.title, ts, content_w);
        const float h = blk.total_height;
        scene.nodes.push_back(SceneText{
            scene.width * 0.5f, cursor_y, std::move(blk), ts,
            is_dark ? ColorRGBA{0.95f, 0.96f, 0.98f, 1.0f} : ColorRGBA{0.10f, 0.12f, 0.16f, 1.0f},
            SceneTextAlign::Center
        });
        cursor_y += h + 8.0f;
    }
    if (model.desc && !model.desc->empty()) {
        TextStyle ds{14.0f, 1.45f, false};
        auto blk = measurer.layout_paragraph(*model.desc, ds, content_w * 0.85f);
        const float h = blk.total_height;
        scene.nodes.push_back(SceneText{
            scene.width * 0.5f, cursor_y, std::move(blk), ds,
            is_dark ? ColorRGBA{0.65f, 0.68f, 0.75f, 1.0f} : ColorRGBA{0.42f, 0.45f, 0.52f, 1.0f},
            SceneTextAlign::Center
        });
        cursor_y += h + 20.0f;
    } else if (show_title && model.title && !model.title->empty()) {
        cursor_y += 16.0f;
    }
    return cursor_y;
}

InfographicSceneIR build_track_infographic_scene(const UnifiedInfographic& model,
                                                 const TemplateDescriptor& desc,
                                                 const Theme& theme,
                                                 const TextMeasurer& measurer,
                                                 float requested_width, bool show_title)
{
    InfographicSceneIR scene{};
    const bool is_dark = (theme.preset == "dark");
    scene.background = is_dark ? ColorRGBA{0.09f, 0.10f, 0.14f, 1.0f}
                               : ColorRGBA{0.98f, 0.99f, 1.00f, 1.0f};

    const float outer_pad = 28.0f;
    const float gap_x = 20.0f;
    const float gap_y = (desc.connector != ConnectorStyle::None) ? 32.0f : 20.0f;
    const float cursor_y = emit_scene_title_header(scene, model, theme, measurer, requested_width, show_title);
    const float content_w = scene.width - 2.0f * outer_pad;

    const std::size_t n = model.items.size();
    if (n == 0) {
        scene.height = cursor_y + outer_pad;
        return scene;
    }

    std::size_t cols = 1;
    if (desc.layout == LayoutType::Row || desc.layout == LayoutType::Timeline) {
        cols = std::min<std::size_t>(n, std::max<std::size_t>(1, static_cast<std::size_t>(content_w / 180.0f)));
    } else if (desc.layout == LayoutType::Grid || desc.layout == LayoutType::Snake || desc.layout == LayoutType::Sector) {
        cols = std::clamp<std::size_t>(static_cast<std::size_t>((content_w + gap_x) / 240.0f), 1, 4);
        cols = std::min(cols, n);
    } else if (desc.layout == LayoutType::Zigzag || desc.layout == LayoutType::Quadrant || desc.layout == LayoutType::BinaryVs) {
        cols = (desc.orientation == FlowOrientation::Horizontal) ? std::min<std::size_t>(n, 4) : std::min<std::size_t>(n, 2);
    }

    const float card_w = (content_w - static_cast<float>(cols - 1) * gap_x) / static_cast<float>(cols);
    const float card_pad = (desc.chrome == NodeChrome::CompactCard) ? 12.0f : 16.0f;
    const float badge_gutter = (desc.accent == AccentWidget::Icon ||
                                desc.accent == AccentWidget::DoneCheck ||
                                desc.chrome == NodeChrome::BadgeCard) ? 36.0f : 0.0f;
    const float inner_text_w = std::max(60.0f, (desc.layout == LayoutType::Stairs ? 0.75f : 1.0f) * card_w - 2.0f * card_pad - badge_gutter);

    struct PreparedCard {
        WrappedTextBlock label_blk;
        WrappedTextBlock desc_blk;
        float intrinsic_h = 0.0f;
    };
    std::vector<PreparedCard> cards(n);
    const std::size_t rows = (n + cols - 1) / cols;
    std::vector<float> row_heights(rows, 0.0f);

    const TextStyle label_style{15.0f, 1.35f, true};
    const TextStyle desc_style{12.5f, 1.45f, false};

    for (std::size_t i = 0; i < n; ++i) {
        const DataItem& item = *model.items[i];
        cards[i].label_blk = measurer.layout_paragraph(item.label, label_style, inner_text_w);
        float h = 2.0f * card_pad + cards[i].label_blk.total_height;
        std::ostringstream details;
        append_details(details, item, 0);
        if (details.tellp() > 0) {
            cards[i].desc_blk = measurer.layout_paragraph(details.str(), desc_style, inner_text_w);
            h += 6.0f + cards[i].desc_blk.total_height;
        }
        cards[i].intrinsic_h = std::max(h, 64.0f);
        row_heights[i / cols] = std::max(row_heights[i / cols], cards[i].intrinsic_h);
    }

    struct SlotBox { float x, y, w, h; };
    std::vector<SlotBox> slots(n);
    float row_y = cursor_y;
    for (std::size_t r = 0; r < rows; ++r) {
        for (std::size_t c = 0; c < cols; ++c) {
            const std::size_t idx = r * cols + c;
            if (idx >= n) break;
            const std::size_t visual_col =
                (desc.layout == LayoutType::Snake && (r % 2 == 1)) ? (cols - 1 - c) : c;
            const float x = outer_pad + static_cast<float>(visual_col) * (card_w + gap_x);
            const float indent = desc.layout == LayoutType::Stairs
                ? std::min(16.0f * idx, card_w * 0.25f) : 0.0f;
            slots[idx] = {x + indent, row_y, card_w - indent, row_heights[r]};
        }
        row_y += row_heights[r] + gap_y;
    }

    // Pass 2A: Emit step connectors underneath card shadows
    if (desc.connector != ConnectorStyle::None && n > 1) {
        for (std::size_t i = 0; i + 1 < n; ++i) {
            const SlotBox& a = slots[i];
            const SlotBox& b = slots[i + 1];
            const float ax = a.x + a.w * 0.5f, ay = a.y + a.h * 0.5f;
            const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;

            ScenePath conn{};
            conn.path.move_to(ax, ay);
            if (desc.connector == ConnectorStyle::CurvedLine) {
                const float mx = (ax + bx) * 0.5f;
                conn.path.cubic_to(mx, ay, mx, by, bx, by);
            } else {
                conn.path.line_to(bx, by);
            }
            conn.stroke = StrokeSpec{pick_palette_color(theme, i, 0.70f), 2.0f, {}, true, true};
            if (desc.connector == ConnectorStyle::Arrow || desc.connector == ConnectorStyle::IconArrow) {
                conn.marker_end = MarkerKind::ArrowHead;
            }
            scene.nodes.push_back(std::move(conn));
        }
    }

    // Pass 2B: Emit styled card containers, accents, text blocks, and interactive HitRegions
    for (std::size_t i = 0; i < n; ++i) {
        const SlotBox& s = slots[i];
        const DataItem& item = *model.items[i];
        const ColorRGBA accent_col = pick_palette_color(theme, i, 1.0f);

        if (desc.chrome != NodeChrome::PlainText) {
            SceneRect card{};
            card.x = s.x;
            card.y = s.y;
            card.width  = s.w;
            card.height = (desc.chrome == NodeChrome::UnderlineText) ? 3.0f : s.h;
            if (desc.chrome == NodeChrome::UnderlineText) {
                card.y = s.y + s.h - 3.0f;
                card.fill = SolidFill{accent_col};
            } else {
                const float r = (desc.chrome == NodeChrome::CapsuleItem) ? (s.h * 0.5f) : 10.0f;
                card.radii = {r, r, r, r};
                card.fill = SolidFill{is_dark ? ColorRGBA{0.14f, 0.16f, 0.22f, 1.0f}
                                              : ColorRGBA{1.0f, 1.0f, 1.0f, 1.0f}};
                card.stroke = StrokeSpec{
                    (desc.elevation == ElevationStyle::TechOutline)
                        ? accent_col
                        : ColorRGBA{accent_col.r, accent_col.g, accent_col.b, 0.30f},
                    (desc.elevation == ElevationStyle::TechOutline) ? 1.8f : 1.0f
                };
                card.shadow = DropShadowSpec{0.0f, 4.0f, 12.0f, ColorRGBA{0.0f, 0.0f, 0.0f, is_dark ? 0.28f : 0.08f}};
            }
            scene.nodes.push_back(std::move(card));
        }

        if (badge_gutter > 0.0f) {
            SceneRect badge{};
            badge.x = s.x + card_pad;
            badge.y = s.y + card_pad;
            badge.width = 24.0f;
            badge.height = 24.0f;
            badge.radii = {12.0f, 12.0f, 12.0f, 12.0f};
            badge.fill = SolidFill{ColorRGBA{accent_col.r, accent_col.g, accent_col.b, 0.16f}};
            badge.allow_rough_stylize = false;
            scene.nodes.push_back(std::move(badge));
            const TextStyle glyph_style{12.0f, 1.2f, true};
            const auto glyph = item.done ? (*item.done ? "✓" : "○")
                                         : item.icon.value_or(std::to_string(i + 1));
            scene.nodes.push_back(SceneText{s.x + card_pad + 12, s.y + card_pad + 4,
                measurer.layout_paragraph(glyph, glyph_style, 24), glyph_style, accent_col,
                SceneTextAlign::Center});
        }

        const float text_x = s.x + card_pad + badge_gutter;
        float text_y = s.y + card_pad;

        scene.nodes.push_back(SceneText{
            text_x, text_y, cards[i].label_blk, label_style,
            is_dark ? ColorRGBA{0.94f, 0.95f, 0.98f, 1.0f} : ColorRGBA{0.12f, 0.14f, 0.18f, 1.0f},
            SceneTextAlign::Left
        });
        text_y += cards[i].label_blk.total_height + 6.0f;

        if (!cards[i].desc_blk.lines.empty()) {
            scene.nodes.push_back(SceneText{
                text_x, text_y, cards[i].desc_blk, desc_style,
                is_dark ? ColorRGBA{0.65f, 0.68f, 0.76f, 1.0f} : ColorRGBA{0.40f, 0.44f, 0.52f, 1.0f},
                SceneTextAlign::Left
            });
        }

        std::string val_str;
        if (item.value) {
            std::ostringstream oss;
            oss << *item.value;
            val_str = oss.str();
        }
        scene.hit_regions.push_back(HitRegion{i, s.x, s.y, s.w, s.h, item.label, val_str});
    }

    scene.height = row_y - gap_y + outer_pad;
    return scene;
}

} // namespace flex::modules::infographic
