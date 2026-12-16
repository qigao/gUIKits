#include "workbench.h"
#include <gUIkits/box.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/widgets/tabs_widget.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <sstream>
#include <utility>

namespace toadstudio {
namespace {

float unit(std::string_view text, float scale) {
  if (text.empty())
    return 0;
  const bool arbitrary = text.front() == '[' && text.back() == ']';
  const auto number =
      std::string(text.substr(arbitrary ? 1 : 0, arbitrary ? text.size() - 2 : text.size()));
  char *end = nullptr;
  const float value = std::strtof(number.c_str(), &end);
  if (end == number.c_str() || !std::isfinite(value))
    return 0;
  if (*end && std::string_view(end) != "px")
    return 0;
  return std::clamp(value * (arbitrary ? 1 : 4), 0.0f, 3000.0f) * scale;
}

float attr_number(std::string_view token, std::size_t offset) {
  auto value = std::string(token.substr(offset));
  const auto n = std::strtol(value.c_str(), nullptr, 10);
  return static_cast<float>(std::clamp(n, 1l, static_cast<long>(max_grid_columns)));
}

unsigned packed(Color value) {
  return (static_cast<unsigned>(value.r * 255 + .5f) << 16) |
         (static_cast<unsigned>(value.g * 255 + .5f) << 8) |
         static_cast<unsigned>(value.b * 255 + .5f);
}

std::string klass(Xml n) { return std::string(widget_kind(n)); }
std::string id_of(Xml n) { return n.attribute("id").value(); }

} // namespace

Color Workbench::class_color(std::string_view key, Color fallback) const {
  const auto slash = key.find('/');
  const std::string name(key.substr(0, slash));
  const auto it = project_.colors.find(name);
  if (it == project_.colors.end()) {
    if (name == "slate-500")
      return rgb(0x64748b);
    if (name == "cyan-300")
      return rgb(0x67e8f9);
    if (name == "rose-300")
      return rgb(0xfda4af);
    if (name == "amber-600")
      return rgb(0xd97706);
    if (name == "emerald-700")
      return rgb(0x047857);
    return fallback;
  }
  const auto value = it->get<std::string>();
  if (value == "transparent")
    return rgb(0, 0);
  if (value.size() != 7 || value.front() != '#')
    return fallback;
  const auto level =
      slash == std::string_view::npos
          ? 1.0f
          : std::clamp(static_cast<float>(std::atoi(std::string(key.substr(slash + 1)).c_str())) /
                           100,
                       0.0f, 1.0f);
  return rgb(static_cast<unsigned>(std::strtoul(value.c_str() + 1, nullptr, 16)), level);
}

Workbench::Style Workbench::style(Xml node, float factor, bool hover) const {
  Style st;
  st.font = 12 * factor;
  st.fill = rgb(0, 0);
  st.text = rgb(light);
  st.stroke = rgb(border);
  const auto set = [&](std::string_view value) {
    const auto group = token_group(value);
    if (group == "display")
      st.hidden = value == "hidden";
    if (group == "axis")
      st.row = value == "flex-row";
    if (value == "flex-1")
      st.grow = 1;
    if (value.rfind("grid-cols-", 0) == 0)
      st.cols = static_cast<int>(attr_number(value, 10));
    if (value.rfind("col-span-", 0) == 0)
      st.span = static_cast<int>(attr_number(value, 9));
    if (group == "gap")
      st.gap = unit(value.substr(4), factor);
    if (group == "width") {
      st.w_full = value == "w-full";
      st.width = unit(value.substr(2), factor);
    }
    if (group == "height") {
      st.h_full = value == "h-full";
      st.height = unit(value.substr(2), factor);
    }
    if (!group.empty() && group.front() == 'p' && value.find('-') != std::string_view::npos) {
      const auto n = unit(value.substr(value.find('-') + 1), factor);
      if (group == "p")
        st.padding.fill(n);
      if (group == "px" || group == "pr")
        st.padding[1] = n;
      if (group == "px" || group == "pl")
        st.padding[3] = n;
      if (group == "py" || group == "pt")
        st.padding[0] = n;
      if (group == "py" || group == "pb")
        st.padding[2] = n;
    }
    if (group == "weight")
      st.bold = value == "font-bold" || value == "font-semibold";
    if (group == "background")
      st.fill = class_color(value.substr(3), st.fill);
    if (group == "textColor")
      st.text = class_color(value.substr(5), st.text);
    if (group == "borderColor")
      st.stroke = class_color(value.substr(7), st.stroke);
    if (group == "stroke")
      st.stroke_width = value != "border-0" ? factor : 0.0f;
    if (group == "fontSize")
      st.font = (value == "text-xs"     ? 11
                 : value == "text-sm"   ? 12
                 : value == "text-base" ? 15
                 : value == "text-lg"   ? 18
                 : value == "text-2xl"  ? 25
                                        : 20) *
                factor;
    if (group == "radius")
      st.radius = (value == "rounded-none"  ? 0
                   : value == "rounded-sm"  ? 2
                   : value == "rounded"     ? 4
                   : value == "rounded-md"  ? 6
                   : value == "rounded-lg"  ? 8
                   : value == "rounded-xl"  ? 12
                   : value == "rounded-2xl" ? 16
                                            : 50) *
                  factor;
    if (group == "items")
      st.stretch = value == "items-stretch";
    if (group == "justify") {
      st.justify_end = value == "justify-end";
      st.justify_center = value == "justify-center";
      st.justify_between = value == "justify-between";
    }
  };
  std::istringstream in(widget_classes(node));
  std::vector<std::pair<std::string, std::string>> overrides;
  for (std::string token; in >> token;) {
    const auto split = token.find(':');
    if (split == std::string::npos)
      set(token);
    else
      overrides.emplace_back(token.substr(0, split), token.substr(split + 1));
  }
  for (const auto &[variant, token] : overrides) {
    if ((variant == "hover" && (hover || s_.variant == "hover")) ||
        (variant == "dark" && s_.variant == "dark"))
      set(token);
  }
  if (widget_resize_ && widget_resize_->revision == project_.revision &&
      widget_resize_->target.selection.id == node.attribute("id").value() &&
      node == project_.node(widget_resize_->target.selection.doc,
                           widget_resize_->target.selection.id)) {
    const auto &resize = *widget_resize_;
    if (resize.width) {
      st.width = *resize.width * factor;
      st.w_full = false;
    }
    if (resize.height) {
      st.height = *resize.height * factor;
      st.h_full = false;
    }
    if (resize.fixes_main_axis()) st.grow = 0;
  }
  return st;
}

float Workbench::desired(Xml node, float factor, bool horizontal) const {
  const auto st = style(node, factor, false);
  const auto explicit_size = horizontal ? st.width : st.height;
  if (explicit_size > 0)
    return explicit_size;
  const auto name = klass(node);
  const auto paddings = horizontal ? st.padding[1] + st.padding[3] : st.padding[0] + st.padding[2];
  if (!container(node)) {
    if (horizontal) {
      if (name == "DataTable" || name == "Chart")
        return 340 * factor;
      if (name == "Input")
        return 150 * factor;
      if (name == "StatCard")
        return 184 * factor;
      const auto caption = node_label(node);
      return std::max(40 * factor,
                      width(caption, st.font, st.bold, false) + paddings + 12 * factor);
    }
    if (name == "DataTable" || name == "Chart")
      return 247 * factor;
    if (name == "StatCard")
      return 73 * factor;
    const float font_size = ui_font_size(st.font);
    if (name == "Switch")
      return std::max(27 * factor, font_size + paddings);
    if (name == "Input" || name == "Select" || name == "Button")
      return std::max(31.0f * factor, font_size * 1.5f + paddings);
    return std::max(19.0f * factor, font_size * 1.45f + paddings);
  }
  const auto children = widgets(node);
  const bool along = st.row == horizontal && st.cols == 0;
  float extent = 0;
  for (const auto item : children) {
    const auto child = desired(item, factor, horizontal);
    if (along)
      extent += child;
    else
      extent = std::max(extent, child);
  }
  if (along && children.size() > 1)
    extent += (children.size() - 1) * st.gap;
  if (name == "Card" && !horizontal && !prop(node, "title").empty())
    extent += 31 * factor;
  return std::max(extent + paddings, horizontal ? 61 * factor : 37 * factor);
}

void Workbench::zoom_stage(int level, float x, float y) {
  level = std::clamp(level, min_zoom, max_zoom);
  if (level == s_.zoom || shell_area_.w <= 0 || shell_area_.h <= 0)
    return;
  zoom_anchor_ = ZoomAnchor{
      x, y, std::clamp((x - shell_area_.x) / shell_area_.w, 0.0f, 1.0f),
      std::clamp((y - shell_area_.y) / shell_area_.h, 0.0f, 1.0f)};
  s_.zoom = level;
  last_stage_.clear();
}

void Workbench::reset_stage_zoom(int level) {
  s_.zoom = std::clamp(level, min_zoom, max_zoom);
  stage_scroll_x_ = stage_scroll_.offset = 0;
  frame_offsets_.erase(stage_frame_doc_);
  zoom_anchor_.reset();
  last_stage_.clear();
}

void Workbench::fit_stage() {
  if (shell_area_.w <= 0 || shell_area_.h <= 0)
    return;
  const auto &viewport = stage_scroll_.rect;
  const float scale = std::min((viewport.w - 2 * canvas_margin_x) / shell_area_.w,
                               (viewport.h - canvas_margin_y) / shell_area_.h);
  reset_stage_zoom(static_cast<int>(std::floor(s_.zoom * scale + 0.001f)));
}

void Workbench::pan_stage(float dx, float dy) {
  stage_scroll_x_ = std::clamp(stage_scroll_x_ + dx, stage_scroll_min_x_, stage_scroll_limit_x_);
  stage_scroll_.offset = std::clamp(stage_scroll_.offset + dy, stage_scroll_.minimum,
                                    stage_scroll_.limit);
}

void Workbench::drag_frame(float x, float y) {
  const auto &viewport = stage_scroll_.rect;
  if (stage_frame_doc_.empty() || viewport.w <= 0 || viewport.h <= 0)
    return;
  const auto &title = frame_drag_->titlebar;
  const auto visible_w = std::min({64.0f, title.w, viewport.w});
  const auto visible_h = std::min({18.0f, title.h, viewport.h});
  frame_drag_->delta = {
      std::clamp(x - press_x_, viewport.x + visible_w - title.right(),
                 viewport.right() - visible_w - title.x),
      std::clamp(y - press_y_, viewport.y + visible_h - title.bottom(),
                 viewport.bottom() - visible_h - title.y)};
}

void Workbench::finish_frame_drag(float x, float y) {
  drag_frame(x, y);
  const auto delta = frame_drag_->delta;
  frame_drag_.reset();
  if (stage_frame_doc_.empty() || (delta.x == 0 && delta.y == 0))
    return;
  // Move any existing pan into the frame placement so the release leaves
  // the frame exactly where the pointer put it.
  auto &placement = frame_offsets_[stage_frame_doc_];
  placement.x += delta.x - stage_scroll_x_;
  placement.y += delta.y - stage_scroll_.offset;
  stage_scroll_x_ = stage_scroll_.offset = 0;
}

void Workbench::update_resize(float x, float y) {
  const float dx = x - press_x_, dy = y - press_y_;
  if (frame_resize_) {
    auto &drag = *frame_resize_;
    const float zoom = s_.zoom / 100.0f;
    const float width = drag.original.w / zoom, height = drag.original.h / zoom;
    if (drag.horizontal)
      drag.size.w = std::clamp((drag.original.w + dx) / zoom, std::min(width, 240.0f), 1600.0f);
    if (drag.vertical)
      drag.size.h = std::clamp((drag.original.h + dy) / zoom, std::min(height, 160.0f), 1600.0f);
  } else if (widget_resize_) {
    auto &drag = *widget_resize_;
    const auto dimension = [&](float initial, float delta) -> std::optional<int> {
      if (std::abs(delta) < 2) return {};
      return static_cast<int>(std::lround(std::clamp((initial + delta) / drag.target.scale,
                                                     16.0f, 3000.0f)));
    };
    drag.width = dimension(drag.target.area.w, dx);
    drag.height = dimension(drag.target.area.h, dy);
  }
}

void Workbench::finish_resize(float x, float y) {
  update_resize(x, y);
  if (frame_resize_) {
    const auto drag = std::move(*frame_resize_);
    frame_resize_.reset();
    const float zoom = s_.zoom / 100.0f;
    if (std::abs(drag.size.w * zoom - drag.original.w) < .01f &&
        std::abs(drag.size.h * zoom - drag.original.h) < .01f)
      return;
    frame_sizes_[drag.document] = drag.size;
    const auto &viewport = stage_scroll_.rect;
    const float centered = viewport.x + std::max(canvas_margin_x, (viewport.w - drag.size.w * zoom) / 2);
    frame_offsets_[drag.document] = {drag.original.x - centered,
                                     drag.original.y - viewport.y - std::max(canvas_margin_top, (viewport.h - drag.size.h * zoom) / 2)};
    stage_scroll_x_ = stage_scroll_.offset = 0;
  } else if (widget_resize_) {
    const auto drag = std::move(*widget_resize_);
    widget_resize_.reset();
    if (drag.revision == project_.revision &&
        project_.resize_widget(drag.target.selection, drag.width, drag.height, drag.fixes_main_axis()))
      synchronize_selection();
  }
}

void Workbench::stage_zoom_controls(Rect r) {
  const auto step = [this](int change) {
    const auto &v = stage_scroll_.rect;
    zoom_stage(s_.zoom + change, v.x + v.w / 2, v.y + v.h / 2);
  };
  const float x = r.x + (r.w - 224) / 2;
  shape({x, r.y, 224, 32}, rgb(0x191d20), 6, rgb(border), 1);
  button({x + 3, r.y + 3, 28, 26}, "−", [step] { step(-zoom_step); }, 0, light, 0, 15, "Zoom out");
  button({x + 32, r.y + 3, 54, 26}, std::to_string(s_.zoom) + "%",
         [this] { reset_stage_zoom(100); }, 0, light, 0, 12, "Reset zoom");
  button({x + 87, r.y + 3, 28, 26}, "+", [step] { step(zoom_step); }, 0, light, 0, 15, "Zoom in");
  line(x + 119, r.y + 6, x + 119, r.y + 26, rgb(border));
  button({x + 124, r.y + 3, 33, 26}, "Fit", [this] { fit_stage(); }, 0, dim, 0, 12);
  button({x + 160, r.y + 3, 28, 26}, "", [this] { s_.grid = !s_.grid; },
         s_.grid ? 0x14362f : 0, s_.grid ? cyan : dim, 0, 12, "Toggle grid", "grid");
  button({x + 191, r.y + 3, 28, 26}, "", [this] { s_.zen = !s_.zen; },
         0, s_.zen ? cyan : dim, 0, 12, "Focus canvas", "expand");
}

void Workbench::stage(Rect r) {
  stage_selection_ = {};
  if (s_.live) {
    stage_scroll_.rect = {};
    shape(r, rgb(0x080b0c));
    text("Preview is running in a separate window", r, 14, light, false, true);
    return;
  }
  const auto doc = s_.selection.doc;
  const auto root = project_.root(doc);
  const auto title = std::string(root.attribute("title").as_string(doc.c_str()));
  shape({r.x, r.y, r.w, 32}, rgb(pane), 0, rgb(border), 1);
  const float tab_width = std::min(r.w * .55f, width(title, 12, true, false) + 40);
  button({r.x + 8, r.y + 4, tab_width, 25}, title, [this] {
    s_.zen = false;
    s_.palette = false;
  }, raised, light, 0, 12, "Show document in project", "window");
  shape({r.x + 12, r.y + 30, tab_width - 8, 2}, rgb(cyan));
  button({r.x + tab_width + 14, r.y + 4, 27, 25}, "", [this] { quick_insert(); },
         pane, dim, 0, 12, "Insert widget", "plus");
  if ((doc == user_page || doc == "DeptManagePage.ui.xml") && r.w > 390)
    button({r.right() - 157, r.y + 4, 149, 24}, s_.embedded ? "Inside MainShell" : "Standalone",
           [this] { s_.embedded = !s_.embedded; }, bg, dim, border, 11, "Toggle embedded shell");
  const float tray_height = s_.tray ? 66 : 0;
  tray_ = {r.x, r.bottom() - tray_height, r.w, tray_height};
  const auto toolbar_y = tray_.y - 44;
  stage_scroll_.rect = {r.x, r.y + 32, r.w, std::max(0.f, toolbar_y - r.y - 32)};
  shape({r.x, r.y + 32, r.w, r.h - 32}, rgb(0x080b0c));
  clip(stage_scroll_.rect, [&] {
    if (s_.grid)
      for (float y = stage_scroll_.rect.y + 9; y < stage_scroll_.rect.bottom(); y += 18)
        for (float x = r.x + 8; x < r.right(); x += 18)
          shape({x, y, 1, 1}, rgb(0x1d2226));

    const auto &active = doc;
    const bool nested = s_.embedded && (active == user_page || active == "DeptManagePage.ui.xml");
    const std::string render_doc = nested ? shell : active;
    const float zoom = s_.zoom / 100.0f;
    const float default_width = std::min(r.w - 2 * canvas_margin_x, s_.stage_width);
    const float default_height = nested || render_doc == shell ? 441.0f
                                 : render_doc == "AuthStore.dm.xml" || render_doc == "app.project.xml"
                                     ? 290.0f : 510.0f;
    FrameSize size{default_width, default_height * std::clamp(default_width / 720.0f, .76f, 1.0f)};
    FrameOffset placement;
    if (std::string_view(project_.root(render_doc).name()) == "ui") {
      stage_frame_doc_ = render_doc;
      if (const auto it = frame_offsets_.find(render_doc); it != frame_offsets_.end())
        placement = it->second;
      if (const auto it = frame_sizes_.find(render_doc); it != frame_sizes_.end())
        size = it->second;
    }
    const bool resizing_frame = frame_resize_ && frame_resize_->document == stage_frame_doc_;
    if (resizing_frame) size = frame_resize_->size;
    if (size.w < 60) return;
    const float frame_width = size.w * zoom;
    const float frame_height = size.h * zoom;
    const float scale = std::clamp(size.w / 720.0f, .76f, 1.0f) * zoom;
    if (frame_drag_ && !stage_frame_doc_.empty()) {
      placement.x += frame_drag_->delta.x;
      placement.y += frame_drag_->delta.y;
    }
    const auto &viewport = stage_scroll_.rect;
    const auto nominal_x = viewport.x + std::max(canvas_margin_x, (r.w - frame_width) / 2);
    const float nominal_y = viewport.y + std::max(canvas_margin_top, (viewport.h - frame_height) / 2);
    if (resizing_frame) {
      placement.x = frame_resize_->original.x + stage_scroll_x_ - nominal_x;
      placement.y = frame_resize_->original.y + stage_scroll_.offset - nominal_y;
    }
    const float origin_x = nominal_x + placement.x;
    const float origin_y = nominal_y + placement.y;
    stage_scroll_min_x_ = std::min(0.0f, origin_x - viewport.x - canvas_margin_x);
    stage_scroll_limit_x_ = std::max(0.0f, origin_x + frame_width + canvas_margin_x -
                                               viewport.right());
    stage_scroll_.minimum = std::min(0.0f, placement.y);
    stage_scroll_.limit = std::max(0.0f, frame_height + canvas_margin_y + placement.y - viewport.h);
    if (frame_drag_ || resizing_frame) {
      // Freeze the camera during the gesture, even when the frame moves
      // back inside the ordinary scroll range.
      stage_scroll_min_x_ = std::min(stage_scroll_min_x_, stage_scroll_x_);
      stage_scroll_limit_x_ = std::max(stage_scroll_limit_x_, stage_scroll_x_);
      stage_scroll_.minimum = std::min(stage_scroll_.minimum, stage_scroll_.offset);
      stage_scroll_.limit = std::max(stage_scroll_.limit, stage_scroll_.offset);
    }
    if (zoom_anchor_) {
      const auto anchor = *zoom_anchor_;
      stage_scroll_x_ = origin_x + frame_width * anchor.fraction_x - anchor.x;
      stage_scroll_.offset = origin_y + frame_height * anchor.fraction_y - anchor.y;
      zoom_anchor_.reset();
    }
    pan_stage(0, 0);
    shell_area_ = {origin_x - stage_scroll_x_, origin_y - stage_scroll_.offset,
                   frame_width, frame_height};
    canvas_zoom_ = zoom;
    shape(shell_area_, rgb(bg), 12 * zoom, rgb(0x333941), 1);
    const Rect bar{shell_area_.x + zoom, shell_area_.y + zoom, shell_area_.w - 2 * zoom, 32 * zoom};
    if (!stage_frame_doc_.empty())
      frame_titlebar_ = bar;
    const bool moving_frame = frame_drag_ ||
        (viewport.inside(mouse_x_, mouse_y_) && frame_titlebar_.inside(mouse_x_, mouse_y_));
    shape(bar, rgb(moving_frame ? raised : 0x171c23), 8 * zoom);
    text(nested ? "MainShell  /  " + title : title, bar.inset(14 * zoom, 0), 14 * zoom, white, true);
    stun::graphics::LinearGradient accent(bar.x / 100, 0, bar.right() / 100, 0);
    accent.add_stop(0, rgb(cyan));
    accent.add_stop(1, rgb(0x925aff));
    out_->draw_rect(bar.x, bar.bottom() - 1, bar.w, 2, 0, gUIkits::Paint(accent),
                    gUIkits::Paint::none(), 0);

    const Rect frame_body{shell_area_.x + zoom, bar.bottom(), shell_area_.w - 2 * zoom,
                          shell_area_.h - 34 * zoom};
    clip(frame_body, [&] {
      if (auto tree = first_widget(project_.root(render_doc))) {
        // Keep the enterprise demo’s live table and route simulation.
        const auto root = project_.root(render_doc);
        const bool demo = root.find_node([](Xml node) {
          return widget_kind(node) == "DataTable" || widget_kind(node) == "Viewport";
        });
        const bool catalog = root.find_node([](Xml node) {
          return widget_catalog(node) != Catalog::Native ||
                 std::string_view(widget_classes(node)).find("rad-") != std::string_view::npos;
        });
        if (demo && !catalog) render_node(tree, render_doc, frame_body, scale);
        else {
          try {
            render_surface(render_doc, frame_body, scale);
          } catch (const std::exception &error) {
            text(error.what(), frame_body.inset(24, 24), 14, white);
          }
        }
      } else {
        const bool project = render_doc == "app.project.xml";
        const auto root = project_.root(render_doc);
        const auto title = project ? root.attribute("name").value() : root.attribute("id").value();
        text(title, {frame_body.x + 23 * zoom, frame_body.y + 18 * zoom,
                     frame_body.w - 46 * zoom, 34 * zoom}, 18 * zoom, white, true);
        label(project ? "app.project.xml · Routes / Modules / Dialogs"
                      : "DataModule · Non-Visual Components",
              {frame_body.x + 23 * zoom, frame_body.y + 57 * zoom,
               frame_body.w - 46 * zoom, 23 * zoom}, 11 * zoom, cyan);
        if (project) {
          const std::string groups[] = {"modules", "windows", "modals"};
          float y = frame_body.y + 94 * zoom;
          for (const auto &group : groups) {
            for (auto item : root.child(group.c_str()).children()) {
              const auto dest = std::string(item.attribute("src").value());
              button(
                  {frame_body.x + 25 * zoom, y, frame_body.w - 50 * zoom, 28 * zoom},
                  std::string(item.attribute("id").value()) + "  →  " + dest,
                  [this, dest] { choose(dest); }, raised, light, border, 11 * zoom);
              y += 34 * zoom;
            }
          }
        }
      }
    });
    canvas_zoom_ = 1;
    if (!stage_frame_doc_.empty()) {
      frame_right_grip_ = {shell_area_.right() + 3, shell_area_.y + shell_area_.h * .46f, 9, 63};
      frame_bottom_grip_ = {shell_area_.x + (shell_area_.w - 63) / 2, shell_area_.bottom() + 3, 63, 9};
      frame_corner_grip_ = {shell_area_.right() + 3, shell_area_.bottom() + 3, 13, 13};
      const auto grip = [&](Rect box, bool active) {
        const bool hovered = stage_scroll_.rect.inside(mouse_x_, mouse_y_) && box.inside(mouse_x_, mouse_y_);
        shape(box, rgb(active || hovered ? cyan : raised), 4, rgb(border), 1);
      };
      grip(frame_right_grip_, resizing_frame && frame_resize_->horizontal && !frame_resize_->vertical);
      grip(frame_bottom_grip_, resizing_frame && frame_resize_->vertical && !frame_resize_->horizontal);
      grip(frame_corner_grip_, resizing_frame && frame_resize_->horizontal && frame_resize_->vertical);
      shape({frame_right_grip_.x + 3, frame_right_grip_.y + 17, 3, 29}, rgb(faint), 2);
      shape({frame_bottom_grip_.x + 17, frame_bottom_grip_.y + 3, 29, 3}, rgb(faint), 2);
      line(frame_corner_grip_.x + 4, frame_corner_grip_.bottom() - 4,
           frame_corner_grip_.right() - 4, frame_corner_grip_.y + 4, rgb(faint));
    }
    draw_selection();
  });
  scrollbar(stage_scroll_);
  const float range = stage_scroll_limit_x_ - stage_scroll_min_x_;
  if (range > 0 && stage_scroll_.rect.h > 0) {
    const auto &viewport = stage_scroll_.rect;
    const float thumb = std::min(viewport.w, std::max(16.0f, viewport.w * viewport.w /
                                                             (viewport.w + range)));
    const float left = viewport.x + (viewport.w - thumb) *
                                        (stage_scroll_x_ - stage_scroll_min_x_) / range;
    shape({left, viewport.bottom() - 4, thumb, 3}, rgb(0x42494d), 2);
  }
  stage_zoom_controls({r.x, toolbar_y, r.w, 32});
  if (s_.tray) draw_tray(tray_);
}

Rect Workbench::register_target(Xml node, const std::string &doc, Rect box, float factor,
                                LayoutAxis parent_axis) {
  const auto id = id_of(node);
  const auto type = klass(node);
  const Selection sel{doc, id};
  const auto active = id == s_.selection.id && doc == s_.selection.doc;
  const bool accepts = container(node);
  const auto hitbox = intersect(box, clip_);
  if (!id.empty() && hitbox.w > 2 && hitbox.h > 2) {
    stage_targets_.push_back({hitbox, sel, accepts && type != "Viewport",
                              parent_axis != LayoutAxis::Column, false, box, factor});
    if (accepts)
      drop_targets_.push_back({hitbox, sel, true});
    hit(hitbox, "Design " + doc + ":" + id, [this, sel] {
      const auto key = sel.doc + ":" + sel.id;
      const auto now = Clock::now();
      const bool double_click = last_stage_ == key && now - last_click_ < 440ms;
      last_stage_ = key;
      last_click_ = now;
      choose(sel.doc, sel.id);
      if (double_click && !container(project_.selected()))
        edit_inline(sel);
    }, nullptr, visual_widget(node.parent())
                     ? std::optional<Selection>{sel} : std::nullopt);
    if (active) {
      stage_selection_ = hitbox;
      if (visual_widget(node.parent()) && project_.docs.at(doc).error.empty())
        widget_size_target_ = WidgetSizeTarget{sel, box, factor, parent_axis};
    }
  }

  return hitbox;
}

void Workbench::backdrop(Xml node, const std::string &doc, Rect box, float factor) {
  const bool accepts = container(node);
  if (s_.grid && node.parent() == project_.root(doc) && accepts) {
    const float pitch = std::max(8.f, 10 * factor);
    const auto ink = rgb(0x6198c3, .065f);
    for (float x = box.x + pitch; x < box.right(); x += pitch)
      line(x, box.y, x, box.bottom(), ink);
    for (float y = box.y + pitch; y < box.bottom(); y += pitch)
      line(box.x, y, box.right(), y, ink);
  }
  if (node.parent() == project_.root(doc) && prop(node.parent(), "canvas") == "constellation") {
    // Keep the backdrop fixed in document space as the frame is panned and scaled.
    struct Point { float x, y; };
    std::array<Point, 64> stars;
    std::uint32_t seed = 124;
    const auto sample = [&] {
      seed = seed * 1664525u + 1013904223u;
      return (seed >> 8) / 16777216.f;
    };
    for (auto &pt : stars)
      pt = {box.x + sample() * box.w, box.y + sample() * box.h};
    for (size_t i = 0; i < stars.size(); ++i) {
      const auto pt = stars[i];
      if (pt.x < box.x + box.w * .41f && pt.y < box.y + box.h * .62f) continue;
      const unsigned ink = i % 3 == 0 ? cyan : i % 3 == 1 ? 0x75afff : 0x9d82ff;
      for (size_t j = 0; j < i; ++j) {
        const auto other = stars[j];
        const float dx = pt.x - other.x, dy = pt.y - other.y;
        if (dx * dx + dy * dy < 10500 * factor * factor)
          line(pt.x, pt.y, other.x, other.y, rgb(ink, .09f));
      }
      out_->draw_circle(pt.x, pt.y, (1.2f + sample() * 1.4f) * factor,
                        gUIkits::Paint::solid(rgb(ink, .47f)), gUIkits::Paint::none(), 0);
    }
  }
}

void Workbench::render_surface(const std::string &doc, Rect frame, float factor) {
  auto &surface = surface_.draw(project_, doc, frame.x, frame.y, frame.w / factor,
                                frame.h / factor, factor, *out_);
  const auto bounds = [&](const gUIkits::Element &element) {
    const auto visual = gUIkits::detail::css_render_world_bounds(&element);
    return Rect{frame.x + visual.x * factor, frame.y + visual.y * factor,
                visual.width * factor, visual.height * factor};
  };
  // Headers target their page even if the body is currently hidden.
  const auto page_header = [&](Rect r, const std::string &id, bool active) {
    const auto area = intersect(r, clip_);
    if (area.w <= 1 || area.h <= 1) return;
    const WidgetTarget target{area, {doc, id}, true, false, true};
    stage_targets_.push_back(target);
    drop_targets_.push_back(target);
    hit(area, "Open page " + doc + ":" + id, [this, doc, id] {
      choose(doc, id);
      choose_tab(Tab::Properties);
    });
    if (area.inside(mouse_x_, mouse_y_))
      shape(area, rgb(cyan, drag_item_ ? .18f : .07f), 4);
    if (active) shape({r.x, r.bottom() - 2, r.w, 2}, rgb(cyan), 0);
  };
  const auto visit = [&](auto &&self, Xml node, LayoutAxis axis) -> void {
    const auto id = id_of(node);
    auto *element = id.empty() ? nullptr : surface.get_by_id(id);
    if (!element) {
      // Native XML can include anonymous wrappers around selectable descendants.
      for (auto child : widgets(node)) self(self, child, axis);
      return;
    }
    if (!native_widget(node) && widget_kind(node) == "Slider") element = element->parent_elem();
    for (auto *p = element; p; p = p->parent_elem())
      if (!p->is_visible()) return;
    auto box = bounds(*element);
    const auto st = style(node, factor, false);
    if (widget_resize_ && widget_resize_->target.selection.id == id) {
      if (widget_resize_->width) box.w = *widget_resize_->width * factor;
      if (widget_resize_->height) box.h = *widget_resize_->height * factor;
    }
    const auto area = register_target(node, doc, box, factor, axis);
    backdrop(node, doc, box, factor);
    if (element->has_class("rad-gradient"))
      draw_widget(node, doc, box, st, factor);
    else if (inline_.id == id && inline_.doc == doc)
      field(InlineText, area.inset(1, 1), "修改文字", true, ui_font_size(st.font));
    if (container(node) && drag_item_ && area.inside(mouse_x_, mouse_y_))
      shape(area, rgb(cyan, .055f), 6, rgb(cyan, .55f), 1.3f);
    if (widget_kind(node) == "Tabs") {
      if (auto *bar = surface.get_by_id(id + "__bar")) {
        auto *tabs = bar->widget_as<gUIkits::TabsWidget>();
        auto cell = bounds(*bar);
        int index = 0;
        for (float width : tabs->header_widths(*bar)) {
          cell.w = width * factor;
          if (auto *panel = tabs->get_tab_page(index))
            page_header(cell, panel->id(), tabs->active_index() == index);
          cell.x += cell.w;
          ++index;
        }
      }
    } else if (widget_kind(node) == "Accordion") {
      const auto active = project_.active_page(node, true);
      for (auto child : widgets(node)) {
        const auto page = id_of(child);
        if (auto *header = surface.get_by_id(page + "__toggle"))
          page_header(bounds(*header), page, child == active);
      }
    }
    const auto children = [&] {
      for (auto child : widgets(node))
        self(self, child, st.cols > 0 ? LayoutAxis::Grid : st.row ? LayoutAxis::Row : LayoutAxis::Column);
    };
    if (widget_kind(node) == "ScrollArea") clip(area, children);
    else children();
  };
  for (auto node : widgets(project_.root(doc))) visit(visit, node, LayoutAxis::Column);
}

void Workbench::render_node(Xml node, const std::string &doc, Rect box, float factor,
                           LayoutAxis parent_axis) {
  if (!node || box.w < 1 || box.h < 1)
    return;
  const auto offset = widget_offset(node);
  box.x += offset.x * factor;
  box.y += offset.y * factor;
  const std::string type = klass(node);
  const auto id = id_of(node);
  const auto st = style(node, factor, box.inside(mouse_x_, mouse_y_));
  if (st.hidden)
    return;
  if (st.fill.a > 0 || st.stroke_width > 0)
    shape(box, st.fill, st.radius, st.stroke, st.stroke_width);
  auto inner = Rect{box.x + st.padding[3], box.y + st.padding[0],
                    box.w - st.padding[3] - st.padding[1], box.h - st.padding[0] - st.padding[2]};

  const auto hitbox = register_target(node, doc, box, factor, parent_axis);
  const bool accepts = container(node);
  const auto active = id == s_.selection.id && doc == s_.selection.doc;
  backdrop(node, doc, box, factor);
  if (type == "Viewport") {
    const std::string current = s_.selection.doc == "DeptManagePage.ui.xml"
                                    ? s_.selection.doc : user_page;
    shape({inner.x, inner.y, inner.w, 27 * factor}, rgb(0x070e20), 0, rgb(border), 1);
    label("<Viewport id=\"" + id + "\" active=\"" + current.substr(0, current.find('.')) + "\" />",
          {inner.x + 9 * factor, inner.y, inner.w - 207 * factor, 27 * factor}, 10 * factor, mint);
    float tx = inner.right() - 197 * factor;
    for (const auto *name : {user_page, "DeptManagePage.ui.xml"}) {
      const bool on = current == name;
      button(
          {tx, inner.y + 4 * factor, 92 * factor, 20 * factor},
          name == user_page ? "员工列表" : "部门管理",
          [this, name] { choose(name); },
          on ? 0x105747 : raised, on ? mint : dim, border, 9 * factor);
      tx += 97 * factor;
    }
    const auto routed = first_widget(project_.root(current));
    render_node(routed, current, {inner.x, inner.y + 28 * factor, inner.w, inner.h - 28 * factor},
                factor);
  } else if (accepts) {
    if (type == "Card" && !prop(node, "title").empty()) {
      text(prop(node, "title"), {inner.x, inner.y, inner.w - 24, 24 * factor}, 12 * factor, white,
           true);
      line(inner.x, inner.y + 27 * factor, inner.right(), inner.y + 27 * factor, rgb(border));
      inner.y += 34 * factor;
      inner.h -= 34 * factor;
    }
    const auto children = widgets(node);
    std::vector<Style> styles;
    styles.reserve(children.size());
    for (auto child : children)
      styles.push_back(style(child, factor, false));
    if (st.cols > 0) {
      const float cell = (inner.w - (st.cols - 1) * st.gap) / st.cols;
      int col = 0, row = 0, rows = 1;
      for (const auto &child : styles) {
        const int span = std::min(st.cols, child.span);
        if (col + span > st.cols) {
          ++rows;
          col = 0;
        }
        col += span;
      }
      col = 0;
      const float h = (inner.h - (rows - 1) * st.gap) / rows;
      for (std::size_t i = 0; i < children.size(); ++i) {
        const auto span = std::min(st.cols, styles[i].span);
        if (col + span > st.cols) {
          ++row;
          col = 0;
        }
        const float slot_width = cell * span + st.gap * (span - 1);
        const auto &child = styles[i];
        render_node(children[i], doc,
                    {inner.x + col * (cell + st.gap), inner.y + row * (h + st.gap),
                     child.width > 0 ? std::min(child.width, slot_width) : slot_width,
                     child.height > 0 ? std::min(child.height, h) : h},
                    factor, LayoutAxis::Grid);
        col += span;
      }
    } else if (!children.empty()) {
      std::vector<float> amounts(children.size());
      float fixed = st.gap * static_cast<float>(children.size() - 1);
      int expand = 0;
      for (std::size_t i = 0; i < children.size(); ++i) {
        if (styles[i].grow || (st.row ? styles[i].w_full : styles[i].h_full))
          ++expand;
        else {
          amounts[i] = desired(children[i], factor, st.row);
          fixed += amounts[i];
        }
      }
      const float span = std::max(0.0f, st.row ? inner.w : inner.h);
      const float rest = std::max(0.0f, span - fixed);
      const float gap =
          st.gap +
          (st.justify_between && children.size() > 1 && !expand ? rest / (children.size() - 1) : 0);
      const float shift = expand ? 0 : st.justify_end ? rest : st.justify_center ? rest / 2 : 0;
      const float ratio = st.row && fixed > span && fixed > 0 ? std::max(.35f, span / fixed) : 1;
      float pos = (st.row ? inner.x : inner.y) + shift;
      for (std::size_t i = 0; i < children.size(); ++i) {
        auto &cs = styles[i];
        const bool expands = cs.grow || (st.row ? cs.w_full : cs.h_full);
        const auto length = expands ? rest / std::max(1, expand) : amounts[i] * ratio;
        const auto cross = st.row ? inner.h : inner.w;
        const auto preferred = st.row ? cs.height : cs.width;
        const auto max_cross = preferred > 0 ? preferred
                               : st.stretch  ? cross
                                             : desired(children[i], factor, !st.row);
        const auto size = std::min(cross, max_cross);
        const auto align = st.stretch ? 0 : (cross - size) / 2;
        const Rect child = st.row ? Rect{pos, inner.y + align, length, size}
                                  : Rect{inner.x + align, pos, size, length};
        render_node(children[i], doc, child, factor, st.row ? LayoutAxis::Row : LayoutAxis::Column);
        pos += length + gap * ratio;
      }
    }
  } else
    draw_widget(node, doc, box, st, factor);
  if (accepts && drag_item_ && hitbox.inside(mouse_x_, mouse_y_))
    shape(hitbox, rgb(active ? 0x16516e : cyan, active ? .12f : .055f), 6, rgb(cyan, .55f), 1.3f);
}

std::optional<Workbench::WidgetPlacement> Workbench::widget_placement(float x, float y) const {
  if (!widget_drag_ || s_.live || s_.quick || s_.font_settings_open ||
      !stage_scroll_.rect.inside(x, y) || gallery_.rect.inside(x, y))
    return {};
  const auto &source = widget_drag_->source;
  const auto item = project_.node(source.doc, source.id);
  if (!item || !project_.docs.at(source.doc).error.empty()) return {};
  for (auto it = stage_targets_.rbegin(); it != stage_targets_.rend(); ++it) {
    if (!it->area.inside(x, y))
      continue;
    // A drag within the widget or onto empty space in its own container is
    // a translation. Keep the original flex/grid slot and the grab point.
    const auto anchor = project_.node(it->selection.doc, it->selection.id);
    bool within_item = false;
    for (auto node = anchor; node; node = node.parent())
      if (node == item) { within_item = true; break; }
    if (!it->page_header && (within_item || anchor == item.parent())) {
      const auto find_target = [&](Xml widget) {
        return std::find_if(stage_targets_.begin(), stage_targets_.end(), [&](const auto &target) {
          return !target.page_header && target.selection.doc == source.doc &&
                 target.selection.id == widget.attribute("id").value();
        });
      };
      const auto origin = find_target(item);
      const auto parent = find_target(item.parent());
      if (origin == stage_targets_.end() || parent == stage_targets_.end()) return {};
      const auto &outer = parent->bounds;
      auto preview = *origin;
      auto &box = preview.area = origin->bounds;
      const auto delta = [&](float movement, float start, float end) {
        const float limited = std::clamp(movement, std::min(0.f, start), std::max(0.f, end));
        return static_cast<int>(std::lround(limited / origin->scale));
      };
      const int dx = delta(x - press_x_, outer.x - box.x, outer.right() - box.right());
      const int dy = delta(y - press_y_, outer.y - box.y, outer.bottom() - box.bottom());
      box.x += dx * origin->scale;
      box.y += dy * origin->scale;
      auto offset = widget_offset(item);
      offset.x += dx;
      offset.y += dy;
      return WidgetPlacement{preview, WidgetDrop::Inside, offset};
    }
    const auto &r = it->area;
    const float position = it->horizontal ? (x - r.x) / r.w : (y - r.y) / r.h;
    const auto drop = it->page_header || (it->accepts_children && position > .25f && position < .75f)
                          ? WidgetDrop::Inside
                          : position < .5f ? WidgetDrop::Before : WidgetDrop::After;
    if (project_.can_move_widget(widget_drag_->source, it->selection, drop))
      return WidgetPlacement{*it, drop};
    return {};
  }
  return {};
}

void Workbench::draw_widget_drag() {
  const auto placement = widget_placement(mouse_x_, mouse_y_);
  if (placement) {
    const auto &target = placement->target;
    const auto &r = target.area;
    clip(stage_scroll_.rect, [&] {
      if (placement->offset)
        shape(r, rgb(cyan, .14f), 6, rgb(cyan), 1.6f);
      else if (placement->drop == WidgetDrop::Inside)
        shape(r, rgb(cyan, .10f), 5, rgb(cyan), 2);
      else if (target.horizontal) {
        const auto x = placement->drop == WidgetDrop::Before ? r.x + 1 : r.right() - 1;
        line(x, r.y, x, r.bottom(), rgb(cyan), 2);
      } else {
        const auto y = placement->drop == WidgetDrop::Before ? r.y + 1 : r.bottom() - 1;
        line(r.x, y, r.right(), y, rgb(cyan), 2);
      }
    });
  }
  const auto label_x = std::clamp(mouse_x_ + 12, 0.0f, std::max(0.0f, window_.right() - 174));
  const auto label_y = std::clamp(mouse_y_ + 10, 0.0f, std::max(0.0f, window_.bottom() - 24));
  const Rect badge{label_x, label_y, 174, 24};
  shape(badge, rgb(0x113149), 5, rgb(placement ? cyan : border), 1);
  label("移动 #" + widget_drag_->source.id, badge.inset(7, 0), 11, placement ? cyan : dim);
}

std::string Workbench::evaluated(Xml node, std::string_view name) const {
  if (name == "text" && !project_.users.empty()) {
    const auto &user = project_.users[std::min(s_.selected_user, project_.users.size() - 1)];
    const auto expr = binding_value(node, name);
    if (expr.find("selectedRow") != std::string::npos) {
      if (expr.find("selectedRow?.dept") != std::string::npos)
        return user.dept + " · " + user.role;
      if (expr.find("selectedRow?.name") != std::string::npos)
        return "当前选中: " + user.name + " (" + user.id + ")";
    }
  }
  return prop(node, name);
}

void Workbench::draw_widget(Xml node, const std::string &doc, Rect r, const Style &st,
                            float factor) {
  const auto type = klass(node);
  const auto id = id_of(node);
  const auto text_ink = packed(st.text);
  const auto content = evaluated(node, "text");
  const auto cell = Rect{r.x + st.padding[3], r.y + st.padding[0],
                         r.w - st.padding[3] - st.padding[1], r.h - st.padding[0] - st.padding[2]};
  if (type == "DataTable") {
    draw_table(node, r, factor);
    return;
  }
  if (type == "Label" && st.bold && st.font >= 24 * factor &&
      prop(project_.root(doc), "canvas") == "constellation") {
    const float length = std::min(cell.w, width(content, st.font, true, false));
    const auto start = st.text;
    const auto end = rgb(0x9667fb);
    for (int i = 0; i < 16; ++i) {
      const float t = i / 15.f;
      Color color{start.r + t * (end.r - start.r), start.g + t * (end.g - start.g),
                  start.b + t * (end.b - start.b), 1};
      clip({cell.x + length * i / 16, cell.y, length / 16, cell.h}, [&] {
        text(content, cell, st.font, packed(color), true);
      });
    }
  } else if (type == "Input") {
    shape(r, st.fill.a > 0 ? st.fill : rgb(0x10182b), st.radius > 0 ? st.radius : 6, rgb(raised),
          1);
    text(prop(node, "placeholder"), r.inset(11 * factor, 0), st.font, dim);
  } else if (type == "Select") {
    text(content, {cell.x, r.y, r.w - 25 * factor, r.h}, st.font, text_ink);
    text("⌄", {r.right() - 17 * factor, r.y, 14 * factor, r.h}, 11 * factor, dim, true);
  } else if (type == "Button") {
    if (id == "btnSync" && r.w > 75 * factor &&
        r.h > std::max(36 * factor, 22 * factor + ui_font_size(st.font))) {
      icon("refresh", {cell.x, r.y + 9 * factor, 13 * factor, 13 * factor}, light);
      text(content, {cell.x, r.y + 18 * factor, r.w - 10 * factor, r.h - 20 * factor}, st.font,
           text_ink, st.bold);
    } else {
      text(content.empty() ? id : content, r.inset(5 * factor, 0), st.font, text_ink, st.bold, true);
    }
  } else if (type == "Slider") {
    const auto number = [&](const char *key, float fallback) {
      const auto value = prop(node, key);
      char *end = nullptr;
      const float n = std::strtof(value.c_str(), &end);
      return end != value.c_str() && std::isfinite(n) ? n : fallback;
    };
    const double low = number("min", 0), high = number("max", 100);
    const float t = high > low ? std::clamp((number("value", 0) - low) / (high - low), 0., 1.) : 0;
    const float y = cell.bottom() - 8 * factor;
    text(content, {cell.x, cell.y, cell.w * .7f, 19 * factor}, st.font, text_ink);
    const auto value = prop(node, "value");
    const float w = std::min(cell.w * .3f, width(value, st.font, false, false) + 1);
    if (prop(node, "showValue") != "false")
      text(value, {cell.right() - w, cell.y, w, 19 * factor}, st.font, dim);
    shape({cell.x, y - 3 * factor, cell.w, 6 * factor}, rgb(0x353b46), 4 * factor);
    shape({cell.x, y - 3 * factor, cell.w * t, 6 * factor}, rgb(cyan), 4 * factor);
    circle(cell.x + cell.w * t, y, 8 * factor, white);
  } else if (type == "Checkbox") {
    const bool checked = prop(node, "checked") == "true";
    const Rect mark{cell.x, cell.y + cell.h / 2 - 10 * factor, 20 * factor, 20 * factor};
    shape(mark, rgb(checked ? cyan : raised), 6 * factor, rgb(0x3b424b), 1);
    if (checked) icon("check", mark.inset(2 * factor, 2 * factor), bg);
    text(content, {mark.right() + 10 * factor, cell.y, cell.w - 30 * factor, cell.h}, st.font, text_ink);
  } else if (type == "Switch") {
    const bool checked = prop(node, "checked") == "true";
    const float size = 21 * factor;
    const Rect bg{cell.x, r.y + (r.h - size) / 2, 41 * factor, size};
    shape(bg, rgb(checked ? cyan : 0x343b45), 11 * factor);
    circle(bg.x + (checked ? 30 : 11) * factor, bg.y + size / 2, 8.5f * factor, white);
    text(content, {bg.right() + 6 * factor, r.y, r.right() - bg.right() - 8 * factor, r.h}, st.font,
         text_ink);
  } else if (type == "StatCard") {
    label(prop(node, "title"), {cell.x, r.y + 7 * factor, cell.w, 23 * factor}, 10 * factor);
    const auto trend = prop(node, "trend");
    const float tag_width = std::min(
        cell.w * .45f, std::max(50 * factor, width(trend, 9 * factor, false, true) + 8 * factor));
    const float tag_height = std::max(15 * factor, ui_font_size(9 * factor) + 5 * factor);
    const Rect tag{cell.right() - tag_width - factor, r.y + 46.5f * factor - tag_height / 2,
                   tag_width, tag_height};
    text(prop(node, "value"), {cell.x, r.y + 32 * factor, tag.x - cell.x - 4 * factor, 26 * factor},
         14 * factor, white, true, false, true);
    shape(tag, rgb(0x123c36), 3);
    label(trend, tag.inset(4 * factor, 0), 9 * factor, mint);
  } else {
    text(content.empty() ? node_label(node) : content, r.inset(std::max(2.0f, st.padding[3]), 0),
         st.font, text_ink, st.bold);
  }
  if (inline_.id == id && inline_.doc == doc)
    field(InlineText, r.inset(1, 1), "修改文字", true, ui_font_size(st.font));
}

void Workbench::draw_table(Xml node, Rect r, float factor) {
  const auto &users = project_.users;
  const float pad = 12 * factor;
  const auto bind_rows = binding_value(node, "rows");
  const auto count = std::to_string(users.size()) + " 条记录";
  const float count_width = std::min(r.w * .4f, width(count, 12 * factor, false, true) + 1);
  const float count_x = r.right() - pad - count_width;
  label("DataTable #" + id_of(node) + (bind_rows.empty() ? "" : " [rows <= " + bind_rows + "]"),
        {r.x + pad, r.y + 5 * factor, count_x - r.x - 2 * pad, 28 * factor}, 12 * factor, dim);
  label(count, {count_x, r.y + 5 * factor, count_width, 28 * factor}, 12 * factor, cyan);
  const Rect table{r.x + pad, r.y + 39 * factor, r.w - 2 * pad, 27 * factor};
  const float fractions[] = {.16f, .18f, .39f, .27f};
  const char *labels[] = {"工号", "姓名", "部门", "角色"};
  float x = table.x;
  line(table.x, table.y, table.right(), table.y, rgb(border));
  for (int i = 0; i < 4; ++i) {
    const auto w = table.w * fractions[i];
    text(labels[i], {x + 7 * factor, table.y, w - 9 * factor, table.h}, 12 * factor, light, true);
    x += w;
  }
  float y = table.bottom();
  for (std::size_t index = 0; index < users.size(); ++index) {
    const auto &u = users[index];
    const Rect row{table.x, y, table.w, 30 * factor};
    if (row.bottom() > r.bottom())
      break;
    if (index == s_.selected_user)
      shape(row, rgb(0x231f58));
    line(row.x, row.bottom(), row.right(), row.bottom(), rgb(border));
    x = row.x;
    const std::string values[] = {u.id, u.name, u.dept, u.role};
    for (int i = 0; i < 4; ++i) {
      const float w = row.w * fractions[i];
      if (i == 3) {
        const float badge_width = std::min(
            w - 9 * factor, std::max(93 * factor, width(values[i], 12 * factor, false, false) +
                                                     8 * factor));
        const float badge_height = std::max(19 * factor, ui_font_size(12 * factor) + 5 * factor);
        const Rect badge{x + 5 * factor, y + (row.h - badge_height) / 2, badge_width, badge_height};
        shape(badge, rgb(0x153a54), 3);
        text(values[i], badge.inset(4 * factor, 0), 12 * factor, cyan);
      } else {
        text(values[i], {x + 7 * factor, row.y, w - 9 * factor, row.h},
             (i == 0 ? 12 : 13) * factor, i == 1 ? white : light, i == 1, false, i == 0);
      }
      x += w;
    }
    y += row.h;
  }
  if (users.empty())
    text("没有符合条件的员工", {table.x, y + 12, table.w, 31}, 11, dim, false, true);
}

void Workbench::draw_selection() {
  if (stage_selection_.w < 2 || stage_selection_.h < 2 || !project_.selected())
    return;
  const auto target = stage_selection_;
  if (widget_drag_ && widget_drag_->started)
    return;
  shape(target, rgb(0, 0), 6, rgb(cyan), 1.6f);
  if (widget_size_target_) {
    const auto &box = widget_size_target_->area;
    if (std::abs(target.right() - box.right()) < .5f &&
        std::abs(target.bottom() - box.bottom()) < .5f) {
      widget_size_grip_ = {target.right() - 6, target.bottom() - 6, 12, 12};
      const bool active = widget_resize_ || widget_size_grip_.inside(mouse_x_, mouse_y_);
      shape(widget_size_grip_, rgb(active ? white : cyan), 3, rgb(0x0a2135), 1);
    }
  }
  if (!widget_size_target_) return;
  const auto &box = widget_size_target_->area;
  const auto scale = widget_size_target_->scale;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) {
      if ((i == 1 && j == 1) || (i == 2 && j == 2)) continue;
      shape({target.x + target.w * i / 2 - 3, target.y + target.h * j / 2 - 3, 6, 6},
            rgb(white), 1, rgb(cyan), 1);
    }
  const float w = std::min(165.f, width(s_.selection.id, 11, false, true) + 27);
  const auto parent = widget_kind(project_.selected().parent());
  const bool page = parent == "Tabs" || parent == "Accordion";
  // Leave page headers available for switching while a page is selected.
  const Rect handle{page ? std::max(target.x, target.right() - w) : target.x,
                    std::max(stage_scroll_.rect.y, target.y - 21), w, 18};
  shape(handle, rgb(cyan), 2, rgb(0x099f7b), 1);
  icon("move", {handle.x + 3, handle.y + 3, 12, 12}, bg);
  label(s_.selection.id, {handle.x + 19, handle.y, w - 21, 18}, 11, bg);
  hit(handle, "Move selected control", [] {}, nullptr, s_.selection);
  const auto size = std::to_string(std::lround(box.w / scale)) + " × " +
                    std::to_string(std::lround(box.h / scale));
  const float tag_w = width(size, 10, true, true) + 10;
  const Rect tag{target.x + (target.w - tag_w) / 2, target.bottom() + 5, tag_w, 17};
  shape(tag, rgb(cyan), 2);
  text(size, tag, 10, bg, true, true, true);
}

void Workbench::draw_tray(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  auto tree = project_.root(s_.selection.doc);
  std::vector<Xml> components;
  for (auto object : tree.child("nonvisual").children("object"))
    components.push_back(object);
  for (auto action : tree.child("actions").children("action"))
    components.push_back(action);
  const auto count = std::to_string(components.size());
  button(
      {r.x + 8, r.y + 4, std::min(274.0f, r.w - 180), 23},
      std::string(s_.tray ? "⌄ " : "› ") + "Delphi 非可视组件 & Action 托盘  " + count + " 项",
      [this] { s_.tray = !s_.tray; }, pane, light, 0, 10);
  if (!s_.tray)
    return;
  if (r.w > 529) {
    const char *kinds[] = {"HttpClient", "Timer", "Action"};
    for (int i = 0; i < 3; ++i) {
      const auto name = std::string(kinds[i]);
      button(
          {r.right() - 219 + i * 70, r.y + 5, 67, 20}, "+ " + name,
          [this, name] {
            const auto options = palette_matches(name);
            for (const auto *item : options)
              if (item->value("kind", "") == name) {
                apply_item(*item, s_.selection);
                break;
              }
          },
          raised,
          i == 0   ? amber
          : i == 1 ? cyan
                   : mint,
          0, 9);
    }
  }
  float x = r.x + 12;
  for (auto item : components) {
    const auto id = id_of(item);
    const bool action = std::string_view(item.name()) == "action";
    const auto label = "#" + id +
                       (action ? "  " + prop(item, "shortcut")
                               : " (" + std::string(item.attribute("class").value()) + ")");
    const auto w = std::min(156.0f, std::max(95.0f, width(label, 10, true, true) + 29));
    if (x + w > r.right() - 4)
      break;
    button(
        {x, r.y + 33, w, 25}, label, [this, doc = s_.selection.doc, id] { choose(doc, id); },
        s_.selection.id == id ? 0x264050 : bg, action ? mint : amber, border, 10,
        "Select component " + id, action ? "zap" : "database");
    x += w + 8;
  }
  if (components.empty())
    label("该文档暂无非可视组件", {r.x + 13, r.y + 36, r.w - 20, 21});
}

} // namespace toadstudio
