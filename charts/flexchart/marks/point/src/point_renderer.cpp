#include "flexchart/point/point_parser.h"
#include "chart_component_internal.h"
#include "flexchart/mark_renderer_registry.h"

extern "C" void flexchart_point_force_link(void) {}

namespace flex {
namespace chart {

class PointMarkRenderer : public MarkRenderer {
public:
    void render(const std::shared_ptr<AstMark>& mark, const std::vector<Record>& records, MarkRenderContext& ctx) override;
};

void PointMarkRenderer::render(const std::shared_ptr<AstMark>& mark, const std::vector<Record>& records, MarkRenderContext& ctx) {
    std::string x_field, y_field, size_field, color_field;
    for (const auto& enc : mark->encodings) {
        if (enc->channel == "x") x_field = enc->field;
        if (enc->channel == "y") y_field = enc->field;
        if (enc->channel == "size") size_field = enc->field;
        if (enc->channel == "color") color_field = enc->field;
    }

    for (size_t i = 0; i < records.size(); ++i) {
        std::string x_val = get_string_val(records[i].get(x_field));
        float px = get_x_pos(x_val, ctx);
        const auto val_y = get_double_val(records[i].get(y_field));
        const auto py = ctx.estimated_plot_h - static_cast<float>(val_y * ctx.y_scale);

        float radius = 4.5f;
        if (!size_field.empty()) {
            float s_val = (float)get_double_val(records[i].get(size_field));
            radius = (s_val / 100.0f) * 20.0f + 2.0f;
        }

        auto point_shape = ctx.arena.create<Shape>();
        point_shape->set_circle(radius);

        const auto series = color_field.empty() ? std::string{} :
            get_string_val(records[i].get(color_field));
        point_shape->set_fill(ctx.series_color(series));
        ctx.record_datum(*point_shape, records[i], x_val, series, val_y);

        point_shape->set_stroke(Color(1.0f, 1.0f, 1.0f), 1.0f);
        point_shape->set_position_absolute(true);
        point_shape->set_anchor(Anchor::Center);
        point_shape->set_position(px, py);
        ctx.overlay->add_child(point_shape);

        if (ctx.instance) {
            std::string anim_id = "point_pop_" + std::to_string(ctx.mark_index) + "_" + std::to_string(i);
            auto timeline = Timeline::create(anim_id.c_str(), ctx.arena);
            auto track = timeline->add_track("scale");
            float delay = i * 0.02f;
            track->add_keyframe(delay, 0.0f);
            track->add_keyframe(delay + 0.5f, 1.0f, Easing::bounce_out());
            ctx.instance->add_timeline(timeline);
            ctx.instance->play(anim_id.c_str(), point_shape);
            point_shape->set_scale(0.0f);

            point_shape->on_hover_enter([inst=ctx.instance, shape=point_shape, mark_idx=ctx.mark_index, i](PointerEvent&) {
                std::string anim_id = "point_hover_in_" + std::to_string(mark_idx) + "_" + std::to_string(i);
                auto timeline = Timeline::create(anim_id.c_str(), *inst->object_allocator());
                auto track = timeline->add_track("scale");
                track->add_keyframe(0.0f, 1.0f);
                track->add_keyframe(0.15f, 1.3f, Easing::ease_out());
                inst->add_timeline(timeline);
                inst->play(anim_id.c_str(), shape);
            });

            point_shape->on_hover_leave([inst=ctx.instance, shape=point_shape, mark_idx=ctx.mark_index, i](PointerEvent&) {
                std::string anim_id = "point_hover_out_" + std::to_string(mark_idx) + "_" + std::to_string(i);
                auto timeline = Timeline::create(anim_id.c_str(), *inst->object_allocator());
                auto track = timeline->add_track("scale");
                track->add_keyframe(0.0f, 1.3f);
                track->add_keyframe(0.15f, 1.0f, Easing::ease_out());
                inst->add_timeline(timeline);
                inst->play(anim_id.c_str(), shape);
            });
        }

        auto label = ctx.arena.create<Text>();
        label->set_content(std::to_string((int)val_y));
        label->set_font_size(11.0f);
        label->set_color(Color(0.44f, 0.5f, 0.56f));
        label->set_position_absolute(true);
        label->set_position(px, py - 12.0f);
        label->set_anchor(Anchor::Center);
        ctx.overlay->add_child(label);
    }
}

} // namespace chart
} // namespace flex
REGISTER_MARK_RENDERER("point", flex::chart::PointMarkRenderer)
