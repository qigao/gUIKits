#include <infographic/ir/scene_ir.h>
#include <algorithm>
#include <cmath>

namespace flex::modules::infographic {

namespace {

// Bit-exact cross-compiler PRNG (SplitMix64) guaranteeing identical SVG snapshots on Linux/macOS/Windows
class DeterministicRng {
public:
    explicit DeterministicRng(uint64_t seed) noexcept
        : state_(seed ? seed : 0x9E3779B97F4A7C15ULL) {}

    uint64_t next_u64() noexcept {
        uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    float jitter(float amp) noexcept {
        const float unit = static_cast<float>(next_u64() >> 40) * (1.0f / 16777216.0f);
        return (unit * 2.0f - 1.0f) * amp;
    }

private:
    uint64_t state_;
};

void append_rough_segment(Path2D& out, float x0, float y0, float x1, float y1,
                          float roughness, DeterministicRng& rng)
{
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::hypot(dx, dy);
    const float amp = std::min(roughness * (0.8f + len * 0.004f), 3.2f);

    for (int pass = 0; pass < 2; ++pass) {
        const float s = (pass == 0) ? 1.0f : 0.65f;
        out.move_to(x0 + rng.jitter(amp * s), y0 + rng.jitter(amp * s));
        const float c1x = x0 + dx * 0.35f + rng.jitter(amp * 1.4f * s);
        const float c1y = y0 + dy * 0.35f + rng.jitter(amp * 1.4f * s);
        const float c2x = x0 + dx * 0.72f + rng.jitter(amp * 1.4f * s);
        const float c2y = y0 + dy * 0.72f + rng.jitter(amp * 1.4f * s);
        out.cubic_to(c1x, c1y, c2x, c2y,
                     x1 + rng.jitter(amp * s), y1 + rng.jitter(amp * s));
    }
}

Path2D build_rect_hachure_path(float x, float y, float w, float h,
                               float gap, float roughness, DeterministicRng& rng)
{
    Path2D hachure;
    for (float c = gap; c < w + h; c += gap) {
        const float dx0 = std::max(0.0f, c - h);
        const float dx1 = std::min(w, c);
        if (dx1 - dx0 < 2.0f) continue;

        const float px0 = x + dx0;
        const float py0 = y + (c - dx0);
        const float px1 = x + dx1;
        const float py1 = y + (c - dx1);

        hachure.move_to(px0 + rng.jitter(roughness * 0.5f), py0 + rng.jitter(roughness * 0.5f));
        hachure.cubic_to(
            (px0 + px1) * 0.5f + rng.jitter(roughness),
            (py0 + py1) * 0.5f + rng.jitter(roughness),
            (px0 + px1) * 0.5f + rng.jitter(roughness),
            (py0 + py1) * 0.5f + rng.jitter(roughness),
            px1 + rng.jitter(roughness * 0.5f),
            py1 + rng.jitter(roughness * 0.5f));
    }
    return hachure;
}

} // namespace

void apply_theme_stylizer_pass(InfographicSceneIR& scene, const Theme& theme) {
    const bool is_rough = (theme.stylize == "rough" || theme.preset == "hand-drawn");
    const bool is_pattern = (theme.stylize == "pattern");
    if (!is_rough && !is_pattern) return;

    DeterministicRng rng(scene.deterministic_seed);
    std::vector<SceneNode> rewritten;
    rewritten.reserve(scene.nodes.size() * 2);

    for (SceneNode& node : scene.nodes) {
        if (auto* rect = std::get_if<SceneRect>(&node)) {
            if (!rect->allow_rough_stylize) {
                rewritten.push_back(std::move(node));
                continue;
            }

            if (const auto* solid = std::get_if<SolidFill>(&rect->fill)) {
                if (solid->color.a > 0.01f) {
                    SceneRect faint_base = *rect;
                    faint_base.fill = SolidFill{{solid->color.r, solid->color.g, solid->color.b,
                                                 solid->color.a * 0.18f}};
                    faint_base.stroke.reset();
                    rewritten.push_back(std::move(faint_base));

                    ScenePath hachure_node{};
                    hachure_node.path = build_rect_hachure_path(
                        rect->x + 2.0f, rect->y + 2.0f,
                        std::max(0.0f, rect->width - 4.0f), std::max(0.0f, rect->height - 4.0f),
                        /*gap=*/7.5f, is_rough ? 1.1f : 0.0f, rng);
                    hachure_node.stroke = StrokeSpec{solid->color, 1.35f, {}, true, true};
                    rewritten.push_back(std::move(hachure_node));
                }
            }

            if (is_rough) {
                const ColorRGBA border_col = rect->stroke
                    ? rect->stroke->color : ColorRGBA{0.20f, 0.23f, 0.28f, 0.85f};
                const float bw = rect->stroke ? rect->stroke->width : 1.5f;

                ScenePath border_path{};
                append_rough_segment(border_path.path, rect->x, rect->y, rect->x + rect->width, rect->y, 1.4f, rng);
                append_rough_segment(border_path.path, rect->x + rect->width, rect->y, rect->x + rect->width, rect->y + rect->height, 1.4f, rng);
                append_rough_segment(border_path.path, rect->x + rect->width, rect->y + rect->height, rect->x, rect->y + rect->height, 1.4f, rng);
                append_rough_segment(border_path.path, rect->x, rect->y + rect->height, rect->x, rect->y, 1.4f, rng);
                border_path.stroke = StrokeSpec{border_col, bw, {}, true, true};
                rewritten.push_back(std::move(border_path));
                continue;
            }
        }
        rewritten.push_back(std::move(node));
    }

    scene.nodes = std::move(rewritten);
}

} // namespace flex::modules::infographic
