#include "workbench.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <sstream>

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
  return static_cast<float>(std::clamp(n, 1l, 24l));
}

unsigned packed(Color value) {
  return (static_cast<unsigned>(value.r * 255 + .5f) << 16) |
         (static_cast<unsigned>(value.g * 255 + .5f) << 8) |
         static_cast<unsigned>(value.b * 255 + .5f);
}

std::string klass(Xml n) { return n.attribute("class").value(); }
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
  std::istringstream in(node.attribute("tw").value());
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

float Workbench::stage_zoom_controls(Rect r) {
  constexpr float step_w = 28, gap = 3;
  const float percent_w = std::max(53.0f, width("200%", 12, true, false) + 10);
  const float fit_w = std::max(50.0f, width("适应", 12, true, false) + 12);
  const bool show_fit = r.w >= 2 * (step_w + gap) + percent_w + fit_w + 2 * gap + 12;
  const float controls_w = 2 * (step_w + gap) + percent_w + (show_fit ? fit_w + 2 * gap : 0);
  const float x = std::max(r.x + 4, r.right() - controls_w - 8);
  const auto step = [this](int change) {
    const auto &viewport = stage_scroll_.rect;
    zoom_stage(s_.zoom + change, viewport.x + viewport.w / 2, viewport.y + viewport.h / 2);
  };
  button({x, r.y, step_w, r.h}, "−", [step] { step(-zoom_step); }, raised,
         s_.zoom == min_zoom ? dim : light, border, 14, "Zoom canvas out");
  button({x + step_w + gap, r.y, percent_w, r.h}, std::to_string(s_.zoom) + "%",
         [this] { reset_stage_zoom(100); }, bg, cyan, border, 12, "Reset canvas zoom to 100%");
  const float plus = x + step_w + percent_w + 2 * gap;
  button({plus, r.y, step_w, r.h}, "+", [step] { step(zoom_step); }, raised,
         s_.zoom == max_zoom ? dim : light, border, 14, "Zoom canvas in");
  if (show_fit)
    button({plus + step_w + 2 * gap, r.y, fit_w, r.h}, "适应",
           [this] { fit_stage(); }, raised, light, border, 12, "Fit canvas to viewport");
  return x;
}

void Workbench::stage(Rect r) {
  stage_selection_ = {};
  if (s_.live) {
    stage_scroll_.rect = {};
    shape(r, rgb(0x080f20));
    text("FlexUI 运行预览已在独立窗口打开", r, 14, light, false, true);
    return;
  }
  const auto doc = s_.selection.doc;
  const auto breadcrumb_h = 32;
  shape({r.x, r.y, r.w, breadcrumb_h}, rgb(0x0c1425), 0, rgb(border), 1);
  float controls_x = r.right();
  clip({r.x, r.y, r.w, breadcrumb_h}, [&] {
    controls_x = stage_zoom_controls({r.x, r.y + 4, r.w, 24});
  });
  const bool embed_control = (doc == user_page || doc == "DeptManagePage.ui.xml") &&
                             controls_x - r.x > 300;
  float breadcrumb_right = controls_x - 8;
  if (embed_control) {
    breadcrumb_right -= 180;
    button(
        {breadcrumb_right, r.y + 5, 174, 21},
        s_.embedded ? "宿主嵌套: MainShell#contentHost" : "独立页面预览",
        [this] { s_.embedded = !s_.embedded; }, 0x25264b, 0xb5b1ff, border, 9,
        "Toggle embedded shell");
  }
  const float doc_width = std::min(width(doc, 11, false, true) + 2, breadcrumb_right - r.x - 11);
  label(doc, {r.x + 11, r.y, doc_width, 31}, 11, cyan);
  if (!s_.selection.id.empty()) {
    const float selection_x = r.x + 19 + doc_width;
    label("›  #" + s_.selection.id, {selection_x, r.y, breadcrumb_right - selection_x, 31},
          10, light);
  }
  const float tray_height = s_.tray ? 66 : 29;
  tray_ = {r.x, r.bottom() - tray_height, r.w, tray_height};
  stage_scroll_.rect = {r.x, r.y + breadcrumb_h, r.w,
                        std::max(0.0f, r.h - breadcrumb_h - tray_height)};
  shape(stage_scroll_.rect, rgb(0x080f20));
  clip(stage_scroll_.rect, [&] {
    for (float y = stage_scroll_.rect.y + 9; y < stage_scroll_.rect.bottom(); y += 18)
      for (float x = r.x + 8; x < r.right(); x += 18)
        shape({x, y, 1.5f, 1.5f}, rgb(0x273a56));

    const auto &active = doc;
    const bool nested = s_.embedded && (active == user_page || active == "DeptManagePage.ui.xml");
    const std::string render_doc = nested ? shell : active;
    const float base_width = std::min(r.w - 2 * canvas_margin_x, s_.stage_width);
    if (base_width < 60)
      return;
    const float zoom = s_.zoom / 100.0f;
    const float frame_width = base_width * zoom;
    const float scale = std::clamp(base_width / 720.0f, .76f, 1.0f) * zoom;
    const float frame_height = nested || render_doc == shell ? 441 * scale
                               : render_doc == "AuthStore.dm.xml" || render_doc == "app.project.xml"
                                   ? 290 * scale
                                   : 400 * scale;
    FrameOffset placement;
    if (std::string_view(project_.root(render_doc).name()) == "ui") {
      stage_frame_doc_ = render_doc;
      if (const auto it = frame_offsets_.find(render_doc); it != frame_offsets_.end())
        placement = it->second;
    }
    if (frame_drag_ && !stage_frame_doc_.empty()) {
      placement.x += frame_drag_->delta.x;
      placement.y += frame_drag_->delta.y;
    }
    const auto &viewport = stage_scroll_.rect;
    const auto nominal_x = viewport.x + std::max(canvas_margin_x, (r.w - frame_width) / 2);
    const float origin_x = nominal_x + placement.x;
    const float origin_y = viewport.y + canvas_margin_top + placement.y;
    stage_scroll_min_x_ = std::min(0.0f, origin_x - viewport.x - canvas_margin_x);
    stage_scroll_limit_x_ = std::max(0.0f, origin_x + frame_width + canvas_margin_x -
                                               viewport.right());
    stage_scroll_.minimum = std::min(0.0f, placement.y);
    stage_scroll_.limit = std::max(0.0f, frame_height + canvas_margin_y + placement.y - viewport.h);
    if (frame_drag_) {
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
    shape(shell_area_, rgb(bg), 12 * zoom, rgb(0x364865), 1);
    const Rect bar{shell_area_.x + zoom, shell_area_.y + zoom, shell_area_.w - 2 * zoom, 32 * zoom};
    if (!stage_frame_doc_.empty())
      frame_titlebar_ = bar;
    const bool moving_frame = frame_drag_ ||
        (viewport.inside(mouse_x_, mouse_y_) && frame_titlebar_.inside(mouse_x_, mouse_y_));
    shape(bar, rgb(moving_frame ? 0x142844 : 0x080f21), 9 * zoom);
    circle(bar.x + 18 * zoom, bar.y + 15 * zoom, 4.6f * zoom, 0xe11d48);
    circle(bar.x + 34 * zoom, bar.y + 15 * zoom, 4.6f * zoom, 0xeab308);
    circle(bar.x + 50 * zoom, bar.y + 15 * zoom, 4.6f * zoom, 0x059669);
    const auto title = nested ? "MainShell [Viewport => " + active + "]" : active;
    const auto *mode = stage_frame_doc_.empty() ? "WYSIWYG" : "拖动标题栏";
    const float mode_width = std::min(bar.w * .4f, width(mode, 11 * zoom, false, true) + 1);
    const float mode_x = bar.right() - mode_width - 9 * zoom;
    label(title, {bar.x + 69 * zoom, bar.y, mode_x - bar.x - 77 * zoom, 30 * zoom},
          12 * zoom, light);
    label(mode, {mode_x, bar.y, mode_width, 30 * zoom}, 11 * zoom, cyan);

    const Rect frame_body{shell_area_.x + zoom, bar.bottom(), shell_area_.w - 2 * zoom,
                          shell_area_.h - 34 * zoom};
    clip(frame_body, [&] {
      if (auto tree = project_.root(render_doc).child("widget")) {
        render_node(tree, render_doc, frame_body, scale);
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
    resize_handle_ = {shell_area_.right() + 3, shell_area_.y + shell_area_.h * .46f, 9, 63};
    shape(resize_handle_, rgb(raised), 4, rgb(border), 1);
    shape({resize_handle_.x + 3, resize_handle_.y + 17, 3, 29}, rgb(faint), 2);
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
    shape({left, viewport.bottom() - 4, thumb, 3}, rgb(0x506784), 2);
  }
  draw_tray(tray_);
}

void Workbench::render_node(Xml node, const std::string &doc, Rect box, float factor,
                             bool horizontal) {
  if (!node || box.w < 1 || box.h < 1)
    return;
  const std::string type = klass(node);
  const auto id = id_of(node);
  const auto st = style(node, factor, box.inside(mouse_x_, mouse_y_));
  if (st.hidden)
    return;
  if (st.fill.a > 0 || st.stroke_width > 0)
    shape(box, st.fill, st.radius, st.stroke, st.stroke_width);
  auto inner = Rect{box.x + st.padding[3], box.y + st.padding[0],
                    box.w - st.padding[3] - st.padding[1], box.h - st.padding[0] - st.padding[2]};

  const Selection sel{doc, id};
  const auto active = id == s_.selection.id && doc == s_.selection.doc;
  const bool accepts = container(node);
  const Rect hitbox{std::max(box.x, clip_.x), std::max(box.y, clip_.y),
                    std::min(box.right(), clip_.right()) - std::max(box.x, clip_.x),
                    std::min(box.bottom(), clip_.bottom()) - std::max(box.y, clip_.y)};
  if (hitbox.w > 2 && hitbox.h > 2) {
    stage_targets_.push_back({hitbox, sel, accepts && type != "Viewport", horizontal});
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
    }, nullptr, std::string_view(node.parent().name()) == "widget"
                     ? std::optional<Selection>{sel} : std::nullopt);
    if (active)
      stage_selection_ = hitbox;
  }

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
    const auto routed = project_.root(current).child("widget");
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
        render_node(children[i], doc,
                    {inner.x + col * (cell + st.gap), inner.y + row * (h + st.gap),
                     cell * span + st.gap * (span - 1), h},
                    factor, true);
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
        render_node(children[i], doc, child, factor, st.row);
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
  for (auto it = stage_targets_.rbegin(); it != stage_targets_.rend(); ++it) {
    if (!it->area.inside(x, y))
      continue;
    const auto &r = it->area;
    const float position = it->horizontal ? (x - r.x) / r.w : (y - r.y) / r.h;
    const auto drop = it->accepts_children && position > .25f && position < .75f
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
      if (placement->drop == WidgetDrop::Inside)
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
  if (type == "Input") {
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
  } else if (type == "Switch") {
    const bool checked = prop(node, "checked") == "true";
    const float size = 15 * factor;
    const Rect bg{cell.x, r.y + (r.h - size) / 2, 28 * factor, size};
    shape(bg, rgb(checked ? 0x059669 : raised), 8 * factor);
    circle(bg.x + (checked ? 20 : 8) * factor, bg.y + size / 2, 5.2f * factor, white);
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
  const float total = std::min(419.0f, stage_scroll_.rect.w - 15);
  const float x =
      std::clamp(target.x, stage_scroll_.rect.x + 4,
                 std::max(stage_scroll_.rect.x + 4, stage_scroll_.rect.right() - total - 4));
  const float y = std::max(stage_scroll_.rect.y + 3, target.y - 30);
  const Rect hud{x, y, total, 25};
  shape(hud, rgb(0x0a2135), 9, rgb(0x157c95), 1);
  const float title = std::min(130.0f, total * .31f);
  const bool movable = std::string_view(project_.selected().parent().name()) == "widget";
  const float title_padding = movable ? 22 : 7;
  if (movable) {
    icon("move", {x + 6, y + 6, 13, 13}, cyan);
    hit({x, y, title, 25}, "Move selected control", [] {}, nullptr, s_.selection);
  }
  label("#" + s_.selection.id + " (" + klass(project_.selected()) + ")",
        {x + title_padding, y, title - title_padding - 2, 25}, 9, cyan);
  const float w = (total - title - 4) / 8;
  using Action = std::pair<const char *, std::function<void()>>;
  const Action actions[] = {{"改字", [this] { edit_inline(s_.selection); }},
                            {"Wrap",
                             [this] {
                               project_.wrap_row();
                               synchronize_selection();
                             }},
                            {"轴",
                             [this] {
                               project_.toggle_axis();
                               synchronize_selection();
                             }},
                            {"↑", [this] { project_.move(-1); }},
                            {"↓", [this] { project_.move(1); }},
                            {"Clone",
                             [this] {
                               project_.duplicate();
                               synchronize_selection();
                             }},
                            {"槽", [this] { project_.jump_slot(); }},
                            {"删", [this] {
                               project_.remove();
                               synchronize_selection();
                             }}};
  for (int i = 0; i < 8; ++i)
    button({x + title + i * w, y + 2, w - 1, 21}, actions[i].first, actions[i].second, 0x172c41,
           i == 7   ? 0xfda4af
           : i == 6 ? amber
                    : cyan,
           0, 9, std::string("Selection ") + actions[i].first);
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
