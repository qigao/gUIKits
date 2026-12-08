#include "flexchart/pie/pie_parser.h"
#include "chart_component_internal.h"
#include "flexchart/mark_renderer_registry.h"
#include <cmath>
#include <algorithm>

extern "C" void flexchart_pie_force_link(void) {}

namespace flex {
namespace chart {

class PieMarkRenderer : public MarkRenderer {
public:
    void render(const std::shared_ptr<AstMark>& mark,
                const std::vector<Record>& records,
                MarkRenderContext& ctx) override;
};

void PieMarkRenderer::render(const std::shared_ptr<AstMark>& mark, const std::vector<Record>& records, MarkRenderContext& ctx) {
    std::string x_field, y_field;
    for (const auto& enc : mark->encodings) {
        if (enc->channel == "theta") y_field = enc->field;
        else if (enc->channel == "color") x_field = enc->field;
    }
    if (y_field.empty() && !mark->encodings.empty()) {
        for (const auto& enc : mark->encodings) { if (enc->channel == "y") y_field = enc->field; }
    }

    double total = 0;
    for (const auto& rec : records) total += get_double_val(rec.get(y_field));
    if (total <= 0) return;

    float cx = ctx.available_plot_w / 2.0f;
    float cy = ctx.estimated_plot_h / 2.0f;
    float r = (std::min)(ctx.available_plot_w, ctx.estimated_plot_h) * 0.4f;

    float start_angle = -FLEX_PI / 2.0f;

    for (size_t i = 0; i < records.size(); ++i) {
        double val = get_double_val(records[i].get(y_field));
        float slice_angle = static_cast<float>((val / total) * 2.0 * FLEX_PI);
        float end_angle = start_angle + slice_angle;

        float x1 = cx + r * std::cos(start_angle);
        float y1 = cy + r * std::sin(start_angle);
        float x2 = cx + r * std::cos(end_angle);
        float y2 = cy + r * std::sin(end_angle);

        int large_arc = slice_angle > FLEX_PI ? 1 : 0;

        char buf[256];
        stbsp_snprintf(buf, sizeof(buf), "M %.4f %.4f L %.4f %.4f A %.4f %.4f 0 %d 1 %.4f %.4f Z",
                       cx, cy, x1, y1, r, r, large_arc, x2, y2);

        auto slice_shape = ctx.arena.create<Shape>();
        slice_shape->set_path(buf);
        const auto series = x_field.empty() ? std::to_string(i + 1) :
            get_string_val(records[i].get(x_field));
        slice_shape->set_fill(ctx.series_color(series));
        slice_shape->set_position_absolute(true);
        slice_shape->set_position(0, 0);
        ctx.overlay->add_child(slice_shape);

        if (ctx.instance) {
            std::string anim_id = "pie_entry_" + std::to_string(i);
            auto timeline = Timeline::create(anim_id.c_str(), *ctx.instance->object_allocator());
            auto track = timeline->add_track("scale");
            float delay = i * 0.1f;
            track->add_keyframe(delay, 0.0f);
            track->add_keyframe(delay + 0.5f, 1.0f, Easing::ease_out());
            ctx.instance->add_timeline(timeline);
            ctx.instance->play(anim_id.c_str(), slice_shape);
            slice_shape->set_scale(0.0f);
        }

        if (ctx.instance) {
            slice_shape->on_hover_enter([inst=ctx.instance, shape=slice_shape, i](PointerEvent&) {
                std::string anim_id = "pie_hover_in_" + std::to_string(i);
                auto timeline = Timeline::create(anim_id.c_str(), *inst->object_allocator());
                auto track = timeline->add_track("scale");
                track->add_keyframe(0.0f, 1.0f);
                track->add_keyframe(0.15f, 1.05f, Easing::ease_out());
                inst->add_timeline(timeline);
                inst->play(anim_id.c_str(), shape);
            });

            slice_shape->on_hover_leave([inst=ctx.instance, shape=slice_shape, i](PointerEvent&) {
                std::string anim_id = "pie_hover_out_" + std::to_string(i);
                auto timeline = Timeline::create(anim_id.c_str(), *inst->object_allocator());
                auto track = timeline->add_track("scale");
                track->add_keyframe(0.0f, 1.05f);
                track->add_keyframe(0.15f, 1.0f, Easing::ease_out());
                inst->add_timeline(timeline);
                inst->play(anim_id.c_str(), shape);
            });
        }

        auto label = ctx.arena.create<Text>();
        std::string label_text = get_string_val(records[i].get(x_field)) + ": " + format_chart_number(val);
        label->set_content(label_text);
        label->set_font_size(14.0f);
        label->set_color(Color(0.25f, 0.35f, 0.45f));
        label->set_position_absolute(true);

        float label_r = r * 1.25f;
        float label_angle = start_angle + slice_angle / 2.0f;
        float lx = cx + cosf(label_angle) * label_r;
        float ly = cy + sinf(label_angle) * label_r;

        label->set_anchor(Anchor::Center);
        label->set_position(lx, ly);
        ctx.overlay->add_child(label);

        start_angle = end_angle;
    }
}

} // namespace chart
} // namespace flex
REGISTER_MARK_RENDERER("pie", flex::chart::PieMarkRenderer)
