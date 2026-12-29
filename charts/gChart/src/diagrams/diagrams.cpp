#include "diagram_preview.h"

#include <gChart/guikits_chart.h>
#include <charts/ui/chart_interaction.h>
#include <charts/ui/chart_theme.h>
#include <flowchart/flowchart_parser_wrapper.h>
#include <flowchart_renderer.h>
#include <flexinfographic.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/core/widget.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/event.h>
#include <gUIkits/text_value_widget.h>
#include <graphics/svg_path_format.h>
#include <guikits_infographic.h>
#include <mindmap_layout.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

extern "C" {
MindmapDiagram *mindmap_parse(const char *input);
void mindmap_free(MindmapDiagram *diagram);
}

namespace gChart::diagrams {
using namespace gUIkits;

namespace {

std::string to_lower(std::string_view text) {
  std::string out(text);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

std::string_view trim_leading(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t' ||
                           text.front() == '\r' || text.front() == '\n')) {
    text.remove_prefix(1);
  }
  return text;
}

void draw_flowchart_node_shape(RenderCommandList &commands,
                               const mermaid::flowchart::RenderedNode &node,
                               float ox, float oy,
                               const Paint &fill, const Paint &border) {
  using gUIkits::graphics::format_svg_path;
  const float x = static_cast<float>(node.x) + ox;
  const float y = static_cast<float>(node.y) + oy;
  const float w = static_cast<float>(node.width);
  const float h = static_cast<float>(node.height);
  const float cx = x + w * 0.5f;
  const float cy = y + h * 0.5f;
  constexpr float sw = 1.5f;
  switch (node.shape) {
    case FC_SHAPE_DIAMOND:
    case FC_SHAPE_RHOMBUS:
    case FC_SHAPE_HEXAGON: {
      char path[192];
      if (node.shape == FC_SHAPE_HEXAGON) {
        format_svg_path(path, sizeof(path),
            "M %.3f %.3f H %.3f L %.3f %.3f L %.3f %.3f H %.3f L %.3f %.3f Z",
            x + w * 0.25f, y, x + w * 0.75f, x + w, cy,
            x + w * 0.75f, y + h, x + w * 0.25f, x, cy);
      } else {
        format_svg_path(path, sizeof(path),
            "M %.3f %.3f L %.3f %.3f L %.3f %.3f L %.3f %.3f Z",
            cx, y, x + w, cy, cx, y + h, x, cy);
      }
      commands.fill_path(path, fill);
      commands.stroke_path(path, border, sw);
      break;
    }
    case FC_SHAPE_CIRCLE:
    case FC_SHAPE_DOUBLECIRCLE: {
      const float r = (std::min)(w, h) * 0.5f;
      commands.draw_circle(cx, cy, r, fill, border, sw);
      if (node.shape == FC_SHAPE_DOUBLECIRCLE && r > 4.0f) {
        commands.draw_circle(cx, cy, r - 4.0f, Paint::none(), border, sw);
      }
      break;
    }
    case FC_SHAPE_ELLIPSE:
      commands.draw_ellipse(cx, cy, w * 0.5f, h * 0.5f, fill, border, sw);
      break;
    default:
      commands.draw_rect(x, y, w, h, node.shape == FC_SHAPE_STADIUM ? h * 0.5f : 7.0f,
                         fill, border, sw);
      break;
  }
}

DiagramScene build_flowchart_scene(const Box *box, const Source &sample,
                                   const charts::ui::ChartThemeTokens &theme) {
  FlowchartDiagram *parsed = nullptr;
  const auto status = flowchart_parse_ex(sample.source.c_str(), &parsed);
  const std::unique_ptr<FlowchartDiagram, decltype(&flowchart_diagram_free)>
      diagram(parsed, &flowchart_diagram_free);
  if (status != FLOWCHART_PARSE_COMPLETE || !diagram) {
    throw std::runtime_error(flowchart_get_last_error());
  }
  constexpr float text_size = 14.5f;
  constexpr float edge_size = 12.0f;
  const Diagram metrics(box, theme);
  for (auto *node = diagram->nodes; node; node = node->next) {
    const auto m = metrics.measure(node->label && *node->label ? node->label : node->id, text_size);
    float w = m.width + 38.0f, h = m.height + 22.0f;
    // Fit the padded text rectangle inside the shape before routing edges.
    // A diamond has two thirds of its width available in its middle third.
    switch (node->shape) {
      case FC_SHAPE_RHOMBUS:
      case FC_SHAPE_DIAMOND:
        w = (std::max)(w, 1.5f * (m.width + 14));
        h = (std::max)(h, 3.0f * (m.height + 6));
        break;
      case FC_SHAPE_HEXAGON:
        w = (std::max)(w, (m.width + 14) * 4 / 3);
        h = (std::max)(h, 2.0f * (m.height + 6));
        break;
      case FC_SHAPE_ELLIPSE:
        w = (std::max)(w, std::sqrt(2.0f) * (m.width + 14));
        h = (std::max)(h, std::sqrt(2.0f) * (m.height + 6));
        break;
      case FC_SHAPE_CIRCLE:
      case FC_SHAPE_DOUBLECIRCLE:
        w = h = (std::max)(h, std::hypot(m.width, m.height) +
                              (node->shape == FC_SHAPE_DOUBLECIRCLE ? 26.0f : 18.0f));
        break;
      default: break;
    }
    flowchart_set_node_size(diagram.get(), node->id, w, h);
  }
  mermaid::flowchart::FlowchartRenderer renderer;
  // Keep gaps proportional to the native labels so fitting an embedded
  // chart to a narrow column does not shrink its text to make room for gaps.
  auto layout = renderer.layout(diagram.get(), 3 * text_size, 4 * text_size);

  double min_x = std::numeric_limits<double>::infinity();
  double min_y = std::numeric_limits<double>::infinity();
  double max_x = -std::numeric_limits<double>::infinity();
  double max_y = -std::numeric_limits<double>::infinity();
  auto include = [&](double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    min_x = (std::min)(min_x, x);
    min_y = (std::min)(min_y, y);
    max_x = (std::max)(max_x, x);
    max_y = (std::max)(max_y, y);
  };
  for (const auto &n : layout.nodes) {
    include(n.x, n.y);
    include(n.x + n.width, n.y + n.height);
  }
  struct EdgeLabel {
    std::string_view text;
    float x, y, width, height;
  };
  std::vector<EdgeLabel> labels;
  for (const auto &e : layout.edges) {
    for (const auto &p : e.points) include(p.x, p.y);
    if (e.label.empty() || e.points.size() < 2) continue;
    const auto mid = e.midpoint();
    const auto m = metrics.measure(e.label, edge_size);
    const float x = static_cast<float>(mid.x) - m.width / 2;
    const float y = static_cast<float>(mid.y) - m.height / 2;
    labels.push_back({e.label, x, y, m.width, m.height});
    include(x - 4, y - 2);
    include(x + m.width + 4, y + m.height + 2);
  }
  if (!std::isfinite(min_x)) {
    min_x = min_y = 0.0;
    max_x = diagram_width;
    max_y = diagram_height;
  }
  constexpr float pad = 24.0f;
  const float ox = pad - static_cast<float>(min_x);
  const float oy = pad - static_cast<float>(min_y);
  const float canvas_w = (std::max)(120.0f, static_cast<float>(max_x - min_x) + pad * 2.0f);
  const float canvas_h = (std::max)(80.0f, static_cast<float>(max_y - min_y) + pad * 2.0f);

  Diagram view(box, theme, canvas_w, canvas_h);
  for (const auto &edge : layout.edges) {
    if (edge.points.size() < 2) continue;
    Color ecolor = theme.muted;
    if (!edge.stroke.empty() && edge.stroke.front() == '#') {
      ecolor = Color::from_hex(edge.stroke.c_str());
    }
    const float sw = edge.stroke_width > 0.0 ? static_cast<float>(edge.stroke_width) : 1.6f;
    for (std::size_t i = 1; i + 1 < edge.points.size(); ++i) {
      view.line(static_cast<float>(edge.points[i - 1].x) + ox,
                static_cast<float>(edge.points[i - 1].y) + oy,
                static_cast<float>(edge.points[i].x) + ox,
                static_cast<float>(edge.points[i].y) + oy,
                ecolor, sw);
    }
    const auto &a = edge.points[edge.points.size() - 2];
    const auto &b = edge.points.back();
    view.arrow(static_cast<float>(a.x) + ox, static_cast<float>(a.y) + oy,
               static_cast<float>(b.x) + ox, static_cast<float>(b.y) + oy, ecolor, false);
  }
  for (const auto &label : labels) {
    view.rect(label.x + ox - 4, label.y + oy - 2, label.width + 8, label.height + 4,
              theme.background, Color::Transparent, 3.0f);
    view.text(label.text, label.x + ox, label.y + oy, edge_size, theme.muted);
  }
  for (const auto &node : layout.nodes) {
    draw_flowchart_node_shape(view.commands, node, ox, oy,
                              Paint::solid(theme.surface), Paint::solid(theme.border));
    const float nx = static_cast<float>(node.x) + ox;
    const float ny = static_cast<float>(node.y) + oy;
    const float nw = static_cast<float>(node.width);
    const float nh = static_cast<float>(node.height);
    const std::string label = node.text.empty() ? node.id : node.text;
    view.center(label, nx + nw * 0.5f, ny + nh * 0.5f, text_size, theme.ink, false);
    view.hit_box(node.id, "node", label, nx, ny, nw, nh);
  }
  return view.finish();
}

DiagramScene build_mindmap_scene(const Box *box, const Source &sample,
                                 const charts::ui::ChartThemeTokens &theme) {
  const std::unique_ptr<MindmapDiagram, decltype(&mindmap_free)>
      diagram(mindmap_parse(sample.source.c_str()), &mindmap_free);
  if (!diagram) throw std::runtime_error("Cannot parse the Mermaid mind map");
  constexpr float text_size = 14.5f;
  const std::string &font = theme.font_family.empty() ? std::string(diagram_font) : theme.font_family;
  std::vector<gUIkits::graphics::TextMetrics> label_metrics;
  mermaid::mindmap::Layout layout;
  const auto status = mermaid::mindmap::layout_mindmap(*diagram, [&](const MindmapNode &node) {
    gUIkits::graphics::TextMetrics metrics{};
    const std::string lbl = node.label ? node.label : "";
    if (!box || !box->measure_text(lbl, font, text_size, false, metrics)) {
      metrics = {static_cast<float>(lbl.size()) * text_size * 0.55f, text_size};
    }
    label_metrics.push_back(metrics);
    return std::pair<double, double>{metrics.width + 28.0, metrics.height + 20.0};
  }, layout);
  if (!status) throw std::runtime_error(status.message);
  if (layout.geometry.nodes.empty()) throw std::runtime_error("Mind map has no nodes");

  constexpr float pad = 20.0f;
  Diagram view(box, theme, static_cast<float>(layout.geometry.width) + pad * 2.0f,
               static_cast<float>(layout.geometry.height) + pad * 2.0f);
  for (const auto &node : layout.geometry.nodes) {
    if (node.parent == glayout::TreeNoParent) continue;
    const auto &parent = layout.geometry.nodes[node.parent];
    view.line(static_cast<float>(parent.x + parent.width * 0.5) + pad,
              static_cast<float>(parent.y + parent.height) + pad,
              static_cast<float>(node.x + node.width * 0.5) + pad,
              static_cast<float>(node.y) + pad,
              theme.border, 1.6f);
  }
  for (std::size_t i = 0; i < layout.nodes.size(); ++i) {
    const auto &node = layout.geometry.nodes[i];
    const bool is_root = node.parent == glayout::TreeNoParent;
    const std::string label = (layout.nodes[i] && layout.nodes[i]->label)
                                  ? std::string(layout.nodes[i]->label)
                                  : ("node-" + std::to_string(i));
    const float nx = static_cast<float>(node.x) + pad;
    const float ny = static_cast<float>(node.y) + pad;
    const float nw = static_cast<float>(node.width);
    const float nh = static_cast<float>(node.height);
    const Color fill = is_root ? theme.accent : theme.surface;
    const Color text_color = is_root ? theme.accent_foreground : theme.ink;
    view.rect(nx, ny, nw, nh, fill, is_root ? theme.accent : theme.border, 8.0f);
    view.center(label, nx + nw * 0.5f, ny + nh * 0.5f, text_size, text_color, is_root);
    view.hit_box(label, is_root ? "root" : "branch", label, nx, ny, nw, nh, static_cast<double>(i));
  }
  return view.finish();
}

} // namespace

DiagramScene build_diagram_scene(const Box *box, Kind kind, std::string_view source,
                                 const charts::ui::ChartThemeTokens &theme, bool polyline) {
  const std::string src_copy(source);
  const Source sample{"diagram", "Diagram", kind, src_copy, polyline};
  switch (kind) {
    case Kind::Flowchart:
      return build_flowchart_scene(box, sample, theme);
    case Kind::Mindmap:
      return build_mindmap_scene(box, sample, theme);
    case Kind::Block:
    case Kind::C4:
    case Kind::ClassDiagram:
    case Kind::ER:
    case Kind::StateDiagram:
      return build_mermaid_graph_scene(box, sample, theme);
    case Kind::Gantt:
    case Kind::Journey:
    case Kind::Kanban:
    case Kind::Sequence:
    case Kind::Timeline:
      return build_mermaid_story_scene(box, sample, theme);
    case Kind::Quadrant:
    case Kind::Sankey:
    case Kind::XYChart:
      return build_mermaid_chart_scene(box, sample, theme);
    case Kind::Dot:
      return build_dot_scene(box, source, theme, polyline);
    default:
      throw std::invalid_argument("Unsupported <diagram> kind");
  }
}

namespace {

class DiagramWidget final : public gUIkits::Widget,
                            public gUIkits::TextValueWidget,
                            public gUIkits::SelectedValueWidget {
public:
  DiagramWidget(std::optional<Kind> explicit_kind, std::string source,
                float width, float height, bool polyline, bool interactive)
      : explicit_kind_(explicit_kind),
        source_(std::move(source)),
        view_width_(width),
        view_height_(height),
        polyline_(polyline),
        interactive_(interactive) {}

  const char *type_name() const override { return "DiagramWidget"; }

  const std::string &text_value() const override { return source_; }

  void set_text_value(const std::string &value) override {
    if (value == source_) return;
    source_ = value;
    scene_dirty_ = true;
    retrigger_reveal_ = true;
    if (auto *host = host_element()) host->mark_paint_dirty();
  }

  gUIkits::TextValueObserverId add_edit_observer(EditObserver) override { return 0; }
  bool remove_edit_observer(gUIkits::TextValueObserverId) override { return false; }

  std::string selection() const override { return selected_id_; }

  void select_value(const std::string &value) override {
    if (value == selected_id_) return;
    selected_id_ = value;
    if (selected_id_.empty()) {
      clear_host_attribute("data-diagram-selection");
    } else {
      set_host_attribute("data-diagram-selection", selected_id_);
    }
    if (auto *host = host_element()) host->mark_paint_dirty();
  }

  bool needs_frame_update(const Element &) const override {
    return motion_.active();
  }

  std::optional<float> motion_progress() const override {
    return motion_.reveal_progress();
  }

  void update(float delta_ms, Element &element) override {
    if (delta_ms <= 0.0f) return;
    const bool reduced = gUIkits::motion::prefers_reduced_motion(element);
    if (motion_.advance(delta_ms, element.computed_style(), reduced)) {
      element.mark_paint_dirty();
    }
  }

  bool handle_event(const Event &event, Element &element) override {
    ensure_built(element);
    const float lx = event.x - element.absolute_x();
    const float ly = event.y - element.absolute_y();
    const auto place = motion_.placement(element.width(), element.height(), scene_.width, scene_.height);

    if (event.type == EventType::MouseDown) {
      dragging_ = interactive_;
      drag_moved_ = false;
      drag_start_x_ = drag_last_x_ = lx;
      drag_start_y_ = drag_last_y_ = ly;
      return interactive_;
    }
    if (event.type == EventType::MouseMove) {
      if (dragging_ && interactive_) {
        const float dx = lx - drag_last_x_;
        const float dy = ly - drag_last_y_;
        drag_last_x_ = lx;
        drag_last_y_ = ly;
        if (std::hypot(lx - drag_start_x_, ly - drag_start_y_) > 4.0f) {
          drag_moved_ = true;
        }
        if (drag_moved_ && motion_.zoom() > 1.001f) {
          motion_.pan_by(element.width(), element.height(), scene_.width, scene_.height, dx, dy, true);
          element.mark_paint_dirty();
          return true;
        }
      }
      float cx = 0.0f, cy = 0.0f;
      place.screen_to_canvas(lx, ly, cx, cy);
      const auto *hit = charts::ui::hit_test_regions(scene_.regions, cx, cy);
      const std::string next_hover = hit ? hit->id : std::string{};
      if (next_hover != hovered_id_) {
        hovered_id_ = next_hover;
        if (hovered_id_.empty()) {
          clear_host_attribute("data-diagram-hover");
          clear_host_attribute("data-diagram-hover-label");
        } else {
          set_host_attribute("data-diagram-hover", hovered_id_);
          set_host_attribute("data-diagram-hover-label", hit->label);
        }
        element.mark_paint_dirty();
      }
      return false;
    }
    if (event.type == EventType::MouseLeave) {
      dragging_ = false;
      if (!hovered_id_.empty()) {
        hovered_id_.clear();
        clear_host_attribute("data-diagram-hover");
        clear_host_attribute("data-diagram-hover-label");
        element.mark_paint_dirty();
      }
      return false;
    }
    if (event.type == EventType::MouseUp) {
      const bool was_drag = drag_moved_;
      dragging_ = false;
      drag_moved_ = false;
      if (was_drag) return true;

      float cx = 0.0f, cy = 0.0f;
      place.screen_to_canvas(lx, ly, cx, cy);
      const auto *hit = charts::ui::hit_test_regions(scene_.regions, cx, cy);
      if (hit) {
        selected_id_ = hit->id;
        last_item_ = UiActivatedItem{hit->id, hit->group, hit->value};
        set_host_attribute("data-diagram-selection", hit->id);
        set_host_attribute("data-diagram-selection-label", hit->label);
        element.mark_paint_dirty();
        emit_host_change(hit->id);
        return false;
      }
      if (!selected_id_.empty()) {
        selected_id_.clear();
        last_item_.reset();
        clear_host_attribute("data-diagram-selection");
        clear_host_attribute("data-diagram-selection-label");
        element.mark_paint_dirty();
        emit_host_change("");
      }
      return false;
    }
    if (event.type == EventType::MouseWheel && interactive_) {
      const float factor = event.delta_y > 0.0f ? 1.15f : (1.0f / 1.15f);
      motion_.magnify_at(element.width(), element.height(), scene_.width, scene_.height,
                         lx, ly, factor, theme_.reduced_motion);
      set_host_attribute("data-diagram-zoom", std::to_string(motion_.zoom()));
      last_item_ = UiActivatedItem{"zoom", "camera", motion_.zoom()};
      element.mark_paint_dirty();
      emit_host_change("zoom");
      return true;
    }
    return false;
  }

  std::optional<UiActivatedItem> activated_item(
      const Element &element, const Event &event) const override {
    if (event.type == EventType::Change && last_item_) {
      return last_item_;
    }
    const float lx = event.x - element.absolute_x();
    const float ly = event.y - element.absolute_y();
    const auto place = motion_.placement(element.width(), element.height(), scene_.width, scene_.height);
    float cx = 0.0f, cy = 0.0f;
    place.screen_to_canvas(lx, ly, cx, cy);
    if (const auto *hit = charts::ui::hit_test_regions(scene_.regions, cx, cy)) {
      return UiActivatedItem{hit->id, hit->group, hit->value};
    }
    return last_item_;
  }

  bool measure_intrinsic_size(const Element &, float, float,
                              float &out_w, float &out_h) const override {
    out_w = view_width_;
    out_h = view_height_;
    return true;
  }

  void sync_host_semantics_for_layout(Element &element) override {
    ensure_built(element);
  }

  void emit_render_commands(const Element &element, RenderCommandList &commands) override {
    ensure_built(element);
    if (element.width() <= 0.0f || element.height() <= 0.0f || scene_.commands.commands().empty()) {
      return;
    }
    const auto place = motion_.placement(element.width(), element.height(), scene_.width, scene_.height);
    const float reveal = motion_.reveal_progress();
    const float slide_y = (1.0f - reveal) * 10.0f;

    commands.save();
    commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
    if (reveal < 0.999f) commands.set_global_alpha(std::clamp(reveal, 0.05f, 1.0f));
    commands.translate(place.tx, place.ty + slide_y);
    commands.scale(place.scale, place.scale);
    commands.append(scene_.commands);
    charts::ui::paint_region_overlays(commands, scene_.regions, theme_,
                                      selected_id_, hovered_id_, highlighted_ids_);
    commands.restore();
  }

private:
  void ensure_built(const Element &element) const {
    auto *self = const_cast<DiagramWidget *>(this);
    const auto next_theme = charts::ui::resolve_chart_theme(element);
    const bool theme_changed = !theme_initialized_ || !theme_.visual_equals(next_theme);
    self->theme_ = next_theme;
    self->theme_initialized_ = true;

    if (const auto *kind_attr = element.attribute("data-diagram-kind");
        kind_attr && *kind_attr != self->applied_kind_attr_) {
      self->applied_kind_attr_ = *kind_attr;
      self->explicit_kind_ = kind_attr->empty() || *kind_attr == "auto"
                                 ? std::nullopt
                                 : parse_kind(*kind_attr);
      self->scene_dirty_ = true;
    }
    if (const auto *src_attr = element.attribute("data-diagram-source");
        src_attr && !src_attr->empty() && *src_attr != self->source_) {
      self->source_ = *src_attr;
      self->scene_dirty_ = true;
      self->retrigger_reveal_ = true;
    }
    if (const auto *sel = element.attribute("data-diagram-selection")) {
      self->selected_id_ = *sel;
    }
    if (const auto *hl = element.attribute("data-diagram-highlight")) {
      self->highlighted_ids_ = charts::ui::parse_id_list(*hl);
    } else {
      self->highlighted_ids_.clear();
    }

    if (self->scene_dirty_ || theme_changed) {
      self->rebuild_scene(element.owner_box_);
      self->scene_dirty_ = false;
      if (self->retrigger_reveal_) {
        self->motion_.trigger_reveal(self->theme_.reduced_motion);
        self->retrigger_reveal_ = false;
      }
    }

    if (const auto *action = element.attribute("data-diagram-action");
        action && !action->empty() && *action != self->applied_action_) {
      self->applied_action_ = *action;
      self->apply_action(*action, element);
    }
  }

  void apply_action(std::string_view action, const Element &element) {
    if (action == "reset") {
      motion_.reset(theme_.reduced_motion);
      set_host_attribute("data-diagram-zoom", "1");
    } else if (action == "zoom-in") {
      motion_.magnify_at(element.width(), element.height(), scene_.width, scene_.height,
                         element.width() * 0.5f, element.height() * 0.5f, 1.35f,
                         theme_.reduced_motion);
      set_host_attribute("data-diagram-zoom", std::to_string(motion_.zoom()));
    } else if (action == "zoom-out") {
      motion_.magnify_at(element.width(), element.height(), scene_.width, scene_.height,
                         element.width() * 0.5f, element.height() * 0.5f, 1.0f / 1.35f,
                         theme_.reduced_motion);
      set_host_attribute("data-diagram-zoom", std::to_string(motion_.zoom()));
    } else if (action.rfind("focus:", 0) == 0) {
      const auto target = action.substr(6);
      if (const auto *region = charts::ui::find_region_by_id(scene_.regions, target)) {
        selected_id_ = region->id;
        set_host_attribute("data-diagram-selection", region->id);
        motion_.focus_region(*region, element.width(), element.height(),
                             scene_.width, scene_.height, theme_.reduced_motion, 2.0f);
        set_host_attribute("data-diagram-zoom", std::to_string(motion_.zoom()));
      }
    }
  }

  void rebuild_scene(const Box *box) {
    scene_ = DiagramScene(box ? box->renderer_capabilities() : gUIkits::graphics::RendererCapabilities{});
    if (source_.empty()) return;
    try {
      const Kind k = explicit_kind_.value_or(detect_kind(source_));
      scene_ = build_diagram_scene(box, k, source_, theme_, polyline_);
      clear_host_attribute("data-diagram-error");
    } catch (const std::exception &ex) {
      set_host_attribute("data-diagram-error", ex.what());
    }
  }

  std::optional<Kind> explicit_kind_;
  std::string applied_kind_attr_;
  std::string source_;
  float view_width_ = diagram_width;
  float view_height_ = diagram_height;
  bool polyline_ = false;
  bool interactive_ = true;

  bool scene_dirty_ = true;
  bool retrigger_reveal_ = true;
  bool theme_initialized_ = false;
  charts::ui::ChartThemeTokens theme_;
  charts::ui::ChartViewportMotion motion_;
  DiagramScene scene_;

  std::string selected_id_;
  std::string hovered_id_;
  std::unordered_set<std::string> highlighted_ids_;
  std::string applied_action_;
  std::optional<UiActivatedItem> last_item_;

  bool dragging_ = false;
  bool drag_moved_ = false;
  float drag_start_x_ = 0.0f, drag_start_y_ = 0.0f;
  float drag_last_x_ = 0.0f, drag_last_y_ = 0.0f;
};

} // namespace

std::optional<Kind> parse_kind(std::string_view name) {
  const auto key = to_lower(name);
  if (key == "flowchart" || key == "graph") return Kind::Flowchart;
  if (key == "mindmap") return Kind::Mindmap;
  if (key == "block" || key == "block-beta") return Kind::Block;
  if (key == "c4" || key == "c4context" || key == "c4container") return Kind::C4;
  if (key == "class" || key == "classdiagram") return Kind::ClassDiagram;
  if (key == "er" || key == "erdiagram") return Kind::ER;
  if (key == "gantt") return Kind::Gantt;
  if (key == "journey") return Kind::Journey;
  if (key == "kanban") return Kind::Kanban;
  if (key == "quadrant" || key == "quadrantchart") return Kind::Quadrant;
  if (key == "sankey" || key == "sankey-beta") return Kind::Sankey;
  if (key == "sequence" || key == "sequencediagram") return Kind::Sequence;
  if (key == "state" || key == "statediagram" || key == "statediagram-v2") return Kind::StateDiagram;
  if (key == "timeline") return Kind::Timeline;
  if (key == "xychart" || key == "xychart-beta") return Kind::XYChart;
  if (key == "dot" || key == "graphviz" || key == "digraph") return Kind::Dot;
  return std::nullopt;
}

Kind detect_kind(std::string_view source) {
  const auto trimmed = trim_leading(source);
  const auto head_end = trimmed.find_first_of(" \t\r\n{(");
  const auto head = to_lower(trimmed.substr(0, head_end));
  if (head == "digraph" || head == "strict") return Kind::Dot;
  if (head == "graph") {
    // DOT uses `graph name { ... }`; Mermaid uses `graph TD/LR/...`
    if (trimmed.find('{') != std::string_view::npos &&
        trimmed.find("->") == std::string_view::npos &&
        trimmed.find("-->") == std::string_view::npos) {
      return Kind::Dot;
    }
    return Kind::Flowchart;
  }
  if (head == "flowchart") return Kind::Flowchart;
  if (head == "sequencediagram") return Kind::Sequence;
  if (head == "mindmap") return Kind::Mindmap;
  if (head == "gantt") return Kind::Gantt;
  if (head == "kanban") return Kind::Kanban;
  if (head == "timeline") return Kind::Timeline;
  if (head == "journey") return Kind::Journey;
  if (head == "classdiagram") return Kind::ClassDiagram;
  if (head == "erdiagram") return Kind::ER;
  if (head.rfind("statediagram", 0) == 0) return Kind::StateDiagram;
  if (head.rfind("block", 0) == 0) return Kind::Block;
  if (head.rfind("c4", 0) == 0) return Kind::C4;
  if (head.rfind("quadrant", 0) == 0) return Kind::Quadrant;
  if (head.rfind("sankey", 0) == 0) return Kind::Sankey;
  if (head.rfind("xychart", 0) == 0) return Kind::XYChart;
  return Kind::Flowchart;
}

gUIkits::WidgetRegistryError register_diagram_widget(gUIkits::WidgetRegistry &registry) {
  gUIkits::UiNodeDescriptor schema;
  schema.kind = gUIkits::UiNodeKind::Widget;
  schema.content = gUIkits::UiContentModel::Empty;
  schema.properties = {
      {"kind", gUIkits::UiPropertyKind::String, false},
      {"source", gUIkits::UiPropertyKind::String, false},
      {"polyline", gUIkits::UiPropertyKind::Boolean, false},
      {"interactive", gUIkits::UiPropertyKind::Boolean, false},
  };
  return registry.register_widget(
      "diagram",
      [](const gUIkits::UiNodeDefinition &node) {
        std::optional<Kind> explicit_kind;
        if (auto it = node.properties.find("kind"); it != node.properties.end()) {
          if (const auto *s = std::get_if<std::string>(&it->second);
              s && !s->empty() && *s != "auto") {
            explicit_kind = parse_kind(*s);
            if (!explicit_kind) {
              throw std::invalid_argument("Unknown <diagram> kind: " + *s);
            }
          }
        }
        std::string source;
        if (auto it = node.properties.find("source"); it != node.properties.end()) {
          if (const auto *s = std::get_if<std::string>(&it->second)) source = *s;
        }
        bool polyline = false;
        if (auto it = node.properties.find("polyline"); it != node.properties.end()) {
          if (const auto *b = std::get_if<bool>(&it->second)) polyline = *b;
        }
        bool interactive = true;
        if (auto it = node.properties.find("interactive"); it != node.properties.end()) {
          if (const auto *b = std::get_if<bool>(&it->second)) interactive = *b;
        }
        return std::make_unique<DiagramWidget>(
            explicit_kind, std::move(source), diagram_width, diagram_height,
            polyline, interactive);
      },
      std::move(schema));
}

Element *create(Box &box, const Source &sample, float plot_width, float plot_height) {
  if (sample.kind == Kind::Mark) {
    throw std::invalid_argument("Use the gChart plot API for JSON options");
  }
  if (sample.kind == Kind::Infographic) {
    flex::modules::infographic::FlexInfographic engine;
    auto parsed = engine.parse(sample.source);
    if (!parsed.success) throw std::runtime_error(parsed.get_error());
    const auto view = flex::modules::infographic::create_guikits_infographic(
        box, *parsed.infographic,
        {plot_width, plot_height, sample.id, sample.name,
         &flex::modules::infographic::build_gchart_delegated_scene});
    if (!view) throw std::runtime_error(view.error);
    return view.root;
  }

  // Validate source eagerly so invalid DSL fails fast just like before.
  const charts::ui::ChartThemeTokens default_theme;
  (void)build_diagram_scene(&box, sample.kind, sample.source, default_theme, sample.polyline);

  auto widget = std::make_unique<DiagramWidget>(
      sample.kind, sample.source, plot_width, plot_height, sample.polyline, true);
  return box.create_with_widget("diagram", std::move(widget), sample.id ? sample.id : "");
}

} // namespace gChart::diagrams

namespace gChart::api {

gUIkits::WidgetRegistryError register_all_chart_widgets(gUIkits::WidgetRegistry &registry,
                                                        ChartSpecResolver resolve) {
  auto err = resolve ? register_chart_widget(registry, std::move(resolve))
                     : register_chart_widget(registry);
  if (err) return err;
  err = gChart::diagrams::register_diagram_widget(registry);
  if (err) return err;
  return flex::modules::infographic::register_infographic_widget(
      registry, &flex::modules::infographic::build_gchart_delegated_scene);
}

} // namespace gChart::api
