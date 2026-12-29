#include <guikits_infographic.h>

#include <charts/ui/chart_frame.h>
#include <charts/ui/chart_interaction.h>
#include <charts/ui/chart_theme.h>
#include <charts/ui/infographic_frame.h>
#include <charts/ui/plot_scene.h>
#include <charts/ui/plot_widget.h>
#include <charts/ui/scene_types.h>
#include <flexinfographic.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/core/widget.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_value_widget.h>
#include <infographic_component.h>
#include <ir/unified_infographic.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace flex::modules::infographic {
namespace {

std::string color_to_hex(const gUIkits::Color& c) {
  auto byte = [](float v) {
    return static_cast<unsigned>(std::clamp(std::lround(v * 255.0f), 0l, 255l));
  };
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
  return std::string(buf);
}

void collect_item_regions(const UnifiedInfographic& info,
                          const gUIkits::tree::Group* plot,
                          float offset_x, float offset_y,
                          float canvas_w, float canvas_h,
                          std::vector<charts::ui::ChartHitRegion>& out) {
  out.clear();
  if (info.items.empty()) return;

  // Collect visible direct child groups/nodes whose bounds are meaningful.
  std::vector<gUIkits::graphics::Bounds> candidate_bounds;
  if (plot) {
    for (const auto* child : plot->children()) {
      if (!child || !child->visible()) continue;
      const auto b = child->bounds().transformed(child->local_transform());
      if (b.width >= 16.0f && b.height >= 16.0f &&
          b.width < canvas_w * 0.96f && b.height < canvas_h * 0.96f) {
        candidate_bounds.push_back({b.x + offset_x, b.y + offset_y, b.width, b.height});
      }
    }
  }

  const std::size_t n = info.items.size();
  const bool exact_match = candidate_bounds.size() >= n;
  // Use the last n non-chrome child bounds when the template emits title/chrome first,
  // or distribute evenly across the plot body as a guaranteed interactive fallback.
  const std::size_t start_idx = exact_match ? (candidate_bounds.size() - n) : 0;

  const std::string tmpl_name = canonical_template_name(info.template_type);
  for (std::size_t i = 0; i < n; ++i) {
    const auto& item = info.items[i];
    if (!item) continue;
    std::string prop_id = item->get_prop("id");
    std::string item_id = !prop_id.empty()
                              ? std::move(prop_id)
                              : (!item->label.empty() ? item->label : ("item-" + std::to_string(i)));
    const double val = item->value.value_or(static_cast<double>(i));
    if (exact_match) {
      const auto& b = candidate_bounds[start_idx + i];
      out.push_back({std::move(item_id), tmpl_name, item->label, val,
                     b.x, b.y, b.width, b.height});
    } else {
      const float pad = 16.0f;
      const float usable_w = (std::max)(40.0f, canvas_w - pad * 2.0f);
      const float usable_h = (std::max)(40.0f, canvas_h - pad * 2.0f);
      const bool horizontal = canvas_w >= canvas_h;
      if (horizontal) {
        const float slot = usable_w / static_cast<float>(n);
        out.push_back({std::move(item_id), tmpl_name, item->label, val,
                       pad + slot * static_cast<float>(i) + 4.0f, pad + usable_h * 0.12f,
                       (std::max)(24.0f, slot - 8.0f), usable_h * 0.76f});
      } else {
        const float slot = usable_h / static_cast<float>(n);
        out.push_back({std::move(item_id), tmpl_name, item->label, val,
                       pad + usable_w * 0.08f, pad + slot * static_cast<float>(i) + 4.0f,
                       usable_w * 0.84f, (std::max)(24.0f, slot - 8.0f)});
      }
    }
  }
}

class InfographicWidget final : public gUIkits::Widget,
                                public gUIkits::TextValueWidget,
                                public gUIkits::SelectedValueWidget {
public:
  using Element = gUIkits::Element;

  InfographicWidget(std::string source, float width, float height,
                    bool interactive, GChartSceneBuilder chart_builder)
      : source_(std::move(source)),
        view_width_(width),
        view_height_(height),
        interactive_(interactive),
        chart_builder_(chart_builder) {}

  const char* type_name() const override { return "InfographicWidget"; }

  const std::string& text_value() const override { return source_; }

  void set_text_value(const std::string& value) override {
    if (value == source_) return;
    source_ = value;
    scene_dirty_ = true;
    retrigger_reveal_ = true;
    if (auto* host = host_element()) host->mark_paint_dirty();
  }

  gUIkits::TextValueObserverId add_edit_observer(EditObserver) override { return 0; }
  bool remove_edit_observer(gUIkits::TextValueObserverId) override { return false; }

  std::string selection() const override { return selected_id_; }

  void select_value(const std::string& value) override {
    if (value == selected_id_) return;
    selected_id_ = value;
    if (selected_id_.empty()) {
      clear_host_attribute("data-infographic-selection");
    } else {
      set_host_attribute("data-infographic-selection", selected_id_);
    }
    if (auto* host = host_element()) host->mark_paint_dirty();
  }

  bool needs_frame_update(const Element& element) const override {
    return motion_.active() || (plot_widget_ && plot_widget_->needs_frame_update(element));
  }

  std::optional<float> motion_progress() const override {
    return motion_.reveal_progress();
  }

  void update(float delta_ms, Element& element) override {
    if (delta_ms <= 0.0f) return;
    bool changed = false;
    const bool reduced = gUIkits::motion::prefers_reduced_motion(element);
    if (motion_.advance(delta_ms, element.computed_style(), reduced)) {
      changed = true;
    }
    if (plot_widget_ && plot_widget_->needs_frame_update(element)) {
      plot_widget_->update(delta_ms, element);
      changed = true;
    }
    if (changed) element.mark_paint_dirty();
  }

  bool handle_event(const gUIkits::Event& event, Element& element) override {
    ensure_built(element);
    const float lx = event.x - element.absolute_x();
    const float ly = event.y - element.absolute_y();
    const auto place = motion_.placement(element.width(), element.height(), canvas_w_, canvas_h_);

    if (event.type == gUIkits::EventType::MouseDown) {
      dragging_ = interactive_;
      drag_moved_ = false;
      drag_start_x_ = drag_last_x_ = lx;
      drag_start_y_ = drag_last_y_ = ly;
      return interactive_;
    }
    if (event.type == gUIkits::EventType::MouseMove) {
      if (dragging_ && interactive_) {
        const float dx = lx - drag_last_x_;
        const float dy = ly - drag_last_y_;
        drag_last_x_ = lx;
        drag_last_y_ = ly;
        if (std::hypot(lx - drag_start_x_, ly - drag_start_y_) > 4.0f) {
          drag_moved_ = true;
        }
        if (drag_moved_ && motion_.zoom() > 1.001f) {
          motion_.pan_by(element.width(), element.height(), canvas_w_, canvas_h_, dx, dy, true);
          element.mark_paint_dirty();
          return true;
        }
      }
      float cx = 0.0f, cy = 0.0f;
      place.screen_to_canvas(lx, ly, cx, cy);
      const auto* hit = charts::ui::hit_test_regions(regions_, cx, cy);
      const std::string next_hover = hit ? hit->id : std::string{};
      if (next_hover != hovered_id_) {
        hovered_id_ = next_hover;
        if (hovered_id_.empty()) {
          clear_host_attribute("data-infographic-hover");
        } else {
          set_host_attribute("data-infographic-hover", hovered_id_);
        }
        element.mark_paint_dirty();
      }
      return false;
    }
    if (event.type == gUIkits::EventType::MouseLeave) {
      dragging_ = false;
      if (!hovered_id_.empty()) {
        hovered_id_.clear();
        clear_host_attribute("data-infographic-hover");
        element.mark_paint_dirty();
      }
      return false;
    }
    if (event.type == gUIkits::EventType::MouseUp) {
      const bool was_drag = drag_moved_;
      dragging_ = false;
      drag_moved_ = false;
      if (was_drag) return true;

      float cx = 0.0f, cy = 0.0f;
      place.screen_to_canvas(lx, ly, cx, cy);
      const auto* hit = charts::ui::hit_test_regions(regions_, cx, cy);
      if (hit) {
        selected_id_ = hit->id;
        last_item_ = gUIkits::UiActivatedItem{hit->id, hit->group, hit->value};
        set_host_attribute("data-infographic-selection", hit->id);
        set_host_attribute("data-infographic-selection-label", hit->label);
        element.mark_paint_dirty();
        emit_host_change(hit->id);
        return false;
      }
      if (!selected_id_.empty()) {
        selected_id_.clear();
        last_item_.reset();
        clear_host_attribute("data-infographic-selection");
        clear_host_attribute("data-infographic-selection-label");
        element.mark_paint_dirty();
        emit_host_change("");
      }
      return false;
    }
    if (event.type == gUIkits::EventType::MouseWheel && interactive_) {
      const float factor = event.delta_y > 0.0f ? 1.15f : (1.0f / 1.15f);
      motion_.magnify_at(element.width(), element.height(), canvas_w_, canvas_h_,
                         lx, ly, factor, theme_.reduced_motion);
      set_host_attribute("data-infographic-zoom", std::to_string(motion_.zoom()));
      last_item_ = gUIkits::UiActivatedItem{"zoom", "camera", motion_.zoom()};
      element.mark_paint_dirty();
      emit_host_change("zoom");
      return true;
    }
    return false;
  }

  std::optional<gUIkits::UiActivatedItem> activated_item(
      const Element& element, const gUIkits::Event& event) const override {
    if (event.type == gUIkits::EventType::Change && last_item_) {
      return last_item_;
    }
    const float lx = event.x - element.absolute_x();
    const float ly = event.y - element.absolute_y();
    const auto place = motion_.placement(element.width(), element.height(), canvas_w_, canvas_h_);
    float cx = 0.0f, cy = 0.0f;
    place.screen_to_canvas(lx, ly, cx, cy);
    if (const auto* hit = charts::ui::hit_test_regions(regions_, cx, cy)) {
      return gUIkits::UiActivatedItem{hit->id, hit->group, hit->value};
    }
    return last_item_;
  }

  bool measure_intrinsic_size(const Element&, float, float, float& out_w, float& out_h) const override {
    out_w = view_width_;
    out_h = view_height_;
    return true;
  }

  void sync_host_semantics_for_layout(Element& element) override {
    ensure_built(element);
  }

  void emit_render_commands(const Element& element, gUIkits::RenderCommandList& commands) override {
    ensure_built(element);
    if (!plot_widget_ || element.width() <= 0.0f || element.height() <= 0.0f) return;

    const auto place = motion_.placement(element.width(), element.height(), canvas_w_, canvas_h_);
    const float reveal = motion_.reveal_progress();
    const float slide_y = (1.0f - reveal) * 10.0f;

    commands.save();
    commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
    if (reveal < 0.999f) commands.set_global_alpha(std::clamp(reveal, 0.05f, 1.0f));
    commands.translate(0.0f, slide_y);

    // Apply PanZoom camera transform relative to PlotWidget's own fit transform.
    const float base_scale = (std::min)(element.width() / canvas_w_, element.height() / canvas_h_);
    const float base_tx = (element.width() - canvas_w_ * base_scale) * 0.5f;
    const float base_ty = (element.height() - canvas_h_ * base_scale) * 0.5f;
    if (std::abs(place.scale - base_scale) > 1e-4f ||
        std::abs(place.tx - base_tx) > 0.1f ||
        std::abs(place.ty - base_ty) > 0.1f) {
      const float zoom_ratio = base_scale > 1e-5f ? (place.scale / base_scale) : 1.0f;
      commands.translate(place.tx - base_tx * zoom_ratio, place.ty - base_ty * zoom_ratio);
      commands.scale(zoom_ratio, zoom_ratio);
    }
    plot_widget_->emit_render_commands(element, commands);

    // Paint selection / hover / highlight rings in logical canvas space.
    commands.restore();
    commands.save();
    commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
    commands.translate(place.tx, place.ty + slide_y);
    commands.scale(place.scale, place.scale);
    charts::ui::paint_region_overlays(commands, regions_, theme_, selected_id_, hovered_id_, highlighted_ids_);
    commands.restore();
  }

private:
  void ensure_built(const Element& element) const {
    auto* self = const_cast<InfographicWidget*>(this);
    const auto next_theme = charts::ui::resolve_chart_theme(element);
    const bool theme_changed = !theme_initialized_ || !theme_.visual_equals(next_theme);
    self->theme_ = next_theme;
    self->theme_initialized_ = true;

    if (const auto* sel = element.attribute("data-infographic-selection")) {
      self->selected_id_ = *sel;
    }
    if (const auto* hl = element.attribute("data-infographic-highlight")) {
      self->highlighted_ids_ = charts::ui::parse_id_list(*hl);
    } else {
      self->highlighted_ids_.clear();
    }
    if (const auto* src_attr = element.attribute("data-infographic-source");
        src_attr && !src_attr->empty() && *src_attr != self->source_) {
      self->source_ = *src_attr;
      self->scene_dirty_ = true;
      self->retrigger_reveal_ = true;
    }

    if (self->scene_dirty_ || theme_changed) {
      self->rebuild_scene();
      self->scene_dirty_ = false;
      if (self->retrigger_reveal_) {
        self->motion_.trigger_reveal(self->theme_.reduced_motion);
        self->retrigger_reveal_ = false;
      }
    }

    if (const auto* action = element.attribute("data-infographic-action");
        action && !action->empty() && *action != self->applied_action_) {
      self->applied_action_ = *action;
      self->apply_action(*action, element);
    }
  }

  void apply_action(std::string_view action, const Element& element) {
    if (action == "reset") {
      motion_.reset(theme_.reduced_motion);
      set_host_attribute("data-infographic-zoom", "1");
    } else if (action == "zoom-in") {
      motion_.magnify_at(element.width(), element.height(), canvas_w_, canvas_h_,
                         element.width() * 0.5f, element.height() * 0.5f, 1.35f,
                         theme_.reduced_motion);
      set_host_attribute("data-infographic-zoom", std::to_string(motion_.zoom()));
    } else if (action == "zoom-out") {
      motion_.magnify_at(element.width(), element.height(), canvas_w_, canvas_h_,
                         element.width() * 0.5f, element.height() * 0.5f, 1.0f / 1.35f,
                         theme_.reduced_motion);
      set_host_attribute("data-infographic-zoom", std::to_string(motion_.zoom()));
    } else if (action.rfind("focus:", 0) == 0) {
      const auto target_id = action.substr(6);
      if (const auto* region = charts::ui::find_region_by_id(regions_, target_id)) {
        selected_id_ = region->id;
        set_host_attribute("data-infographic-selection", region->id);
        motion_.focus_region(*region, element.width(), element.height(), canvas_w_, canvas_h_,
                             theme_.reduced_motion, 1.85f);
        set_host_attribute("data-infographic-zoom", std::to_string(motion_.zoom()));
      }
    }
  }

  void rebuild_scene() {
    plot_widget_.reset();
    regions_.clear();
    if (source_.empty()) return;

    FlexInfographic engine;
    auto parsed = engine.parse(source_);
    if (!parsed.success || !parsed.infographic) {
      set_host_attribute("data-infographic-error", parsed.get_error());
      return;
    }
    clear_host_attribute("data-infographic-error");

    auto& info = *parsed.infographic;
    // Apply CSS/Tailwind theme palette if the DSL did not force explicit colors or when dark mode is active.
    if (theme_.is_dark) {
      info.theme.preset = "dark";
      info.theme.custom_properties["background"] = color_to_hex(theme_.background);
      info.theme.custom_properties["text"] = color_to_hex(theme_.ink);
    }
    if (info.theme.palette.empty()) {
      for (std::size_t i = 0; i < 5; ++i) {
        info.theme.palette.push_back(color_to_hex(theme_.series_color(i)));
      }
    }

    auto instance = flex::PlotScene::create(view_width_, view_height_);
    InfographicComponentBuildOptions build_options;
    build_options.show_background = false;
    build_options.show_title = true;
    build_options.chart_builder = chart_builder_;
    auto* plot = InfographicComponent::build(info, *instance, view_width_, view_height_, build_options);
    if (!plot) return;

    float left = 0.0f, top = 0.0f;
    float right = plot->layout_width(), bottom = plot->layout_height();
    for (const auto* child : plot->children()) {
      if (!child->visible()) continue;
      const auto bounds = child->bounds().transformed(child->local_transform());
      left = (std::min)(left, bounds.x);
      top = (std::min)(top, bounds.y);
      right = (std::max)(right, bounds.x + bounds.width);
      bottom = (std::max)(bottom, bounds.y + bounds.height);
    }
    canvas_w_ = (std::max)(1.0f, right - left);
    canvas_h_ = (std::max)(1.0f, bottom - top);
    plot->set_position(-left, -top);
    instance->scene()->set_size(canvas_w_, canvas_h_);

    collect_item_regions(info, plot, -left, -top, canvas_w_, canvas_h_, regions_);
    plot_widget_ = charts::ui::create_plot_widget(instance, plot, view_width_, view_height_, false);
  }

  std::string source_;
  float view_width_ = 600.0f;
  float view_height_ = 420.0f;
  float canvas_w_ = 600.0f;
  float canvas_h_ = 420.0f;
  bool interactive_ = true;
  GChartSceneBuilder chart_builder_ = nullptr;

  bool scene_dirty_ = true;
  bool retrigger_reveal_ = true;
  bool theme_initialized_ = false;
  charts::ui::ChartThemeTokens theme_;
  charts::ui::ChartViewportMotion motion_;

  std::unique_ptr<gUIkits::Widget> plot_widget_;
  std::vector<charts::ui::ChartHitRegion> regions_;
  std::string selected_id_;
  std::string hovered_id_;
  std::unordered_set<std::string> highlighted_ids_;
  std::string applied_action_;
  std::optional<gUIkits::UiActivatedItem> last_item_;

  bool dragging_ = false;
  bool drag_moved_ = false;
  float drag_start_x_ = 0.0f, drag_start_y_ = 0.0f;
  float drag_last_x_ = 0.0f, drag_last_y_ = 0.0f;
};

}  // namespace

gUIkits::WidgetRegistryError register_infographic_widget(
    gUIkits::WidgetRegistry& registry, GChartSceneBuilder chart_builder) {
  gUIkits::UiNodeDescriptor schema;
  schema.kind = gUIkits::UiNodeKind::Widget;
  schema.content = gUIkits::UiContentModel::Empty;
  schema.properties = {
      {"source", gUIkits::UiPropertyKind::String, false},
      {"interactive", gUIkits::UiPropertyKind::Boolean, false},
  };
  return registry.register_widget(
      "infographic",
      [chart_builder](const gUIkits::UiNodeDefinition& node) {
        std::string source;
        if (auto it = node.properties.find("source"); it != node.properties.end()) {
          if (const auto* s = std::get_if<std::string>(&it->second)) source = *s;
        }
        bool interactive = true;
        if (auto it = node.properties.find("interactive"); it != node.properties.end()) {
          if (const auto* b = std::get_if<bool>(&it->second)) interactive = *b;
        }
        return std::make_unique<InfographicWidget>(
            std::move(source), 600.0f, 420.0f, interactive, chart_builder);
      },
      std::move(schema));
}

GuiKitsInfographicResult create_guikits_infographic(
    gUIkits::Box& box, const UnifiedInfographic& infographic,
    const InfographicViewOptions& options) {
  if (!std::isfinite(options.width) || !std::isfinite(options.height) ||
      options.width <= 0.0f || options.height <= 0.0f) {
    return {nullptr, nullptr,
            "Infographic view dimensions must be finite and positive"};
  }
  if (options.accessible_label.empty()) {
    return {nullptr, nullptr,
            "Infographic accessible label must not be empty"};
  }

  try {
    auto instance = flex::PlotScene::create(options.width, options.height);
    InfographicComponentBuildOptions build_options;
    build_options.show_background = false;
    build_options.show_title = false;
    build_options.chart_builder = options.chart_builder;
    auto* plot = InfographicComponent::build(
        infographic, *instance, options.width, options.height, build_options);
    if (!plot) {
      return {nullptr, nullptr,
              "Infographic layout renderer returned no plot"};
    }
    float left = 0.0f;
    float top = 0.0f;
    float right = plot->layout_width();
    float bottom = plot->layout_height();
    for (const auto* child : plot->children()) {
      if (!child->visible()) continue;
      const auto bounds = child->bounds().transformed(child->local_transform());
      left = (std::min)(left, bounds.x);
      top = (std::min)(top, bounds.y);
      right = (std::max)(right, bounds.x + bounds.width);
      bottom = (std::max)(bottom, bounds.y + bounds.height);
    }
    const float canvas_width = right - left;
    const float canvas_height = bottom - top;
    plot->set_position(-left, -top);
    instance->scene()->set_size(canvas_width, canvas_height);
    auto widget = charts::ui::create_plot_widget(
        instance, plot, options.width, options.height, false);

    if (infographic.category == TemplateCategory::Chart) {
      charts::ui::ChartFrameOptions frame_options;
      frame_options.title = infographic.get_title();
      frame_options.chart_id = options.view_id;
      frame_options.accessible_label = options.accessible_label;

      std::vector<charts::ui::ChartLegendEntry> legends;
      legends.reserve(infographic.items.size());
      for (std::size_t index = 0; index < infographic.items.size(); ++index) {
        const auto& item = infographic.items[index];
        if (!item) {
          throw std::invalid_argument("infographic legend item must not be null");
        }
        std::string color;
        if (!infographic.theme.palette.empty()) {
          color = infographic.theme.palette[
              index % infographic.theme.palette.size()];
        }
        legends.push_back({item->label, item->label, std::move(color)});
      }
      const auto frame = charts::ui::create_chart_frame_with_plot(
          box, frame_options, legends, std::move(widget),
          options.width, options.height, "infographic");
      return {frame.frame.root, frame.plot, {}};
    }

    charts::ui::InfographicFrameOptions frame_options;
    frame_options.title = infographic.title.value_or("");
    frame_options.view_id = options.view_id;
    frame_options.accessible_label = options.accessible_label;
    frame_options.width = options.width;
    frame_options.height = options.height;
    const auto frame = charts::ui::create_infographic_frame_with_plot(
        box, frame_options, std::move(widget));
    return {frame.root, frame.plot, {}};
  } catch (const std::exception& error) {
    return {nullptr, nullptr, error.what()};
  }
}

}  // namespace flex::modules::infographic
