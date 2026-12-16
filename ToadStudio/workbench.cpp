#include "workbench.h"

#include <gUIkits/text_util.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>

namespace toadstudio {
Rect intersect(Rect a, Rect b) {
  const auto x = std::max(a.x, b.x), y = std::max(a.y, b.y);
  return {x, y, std::max(0.0f, std::min(a.right(), b.right()) - x),
          std::max(0.0f, std::min(a.bottom(), b.bottom()) - y)};
}

namespace {

const char *mode_names[] = {"Visual", "Split", "Code"};
const char *variants[] = {"", "hover", "dark"};

const char *font_for(std::uint32_t cp, bool mono) {
  if (cp >= 0x3000 && cp <= 0xffef)
    return "studio-cjk";
  if (cp >= 0x1f300)
    return gUIkits::get_emoji_font_name();
  return mono ? "studio-mono" : "sans-serif";
}

struct FontRun {
  std::string text;
  const char *font;
};

std::vector<FontRun> runs(const std::string &value, bool mono) {
  std::vector<FontRun> result;
  for (const auto &segment : gUIkits::segment_text(value)) {
    if (segment.type == gUIkits::TextSegmentType::Emoji) {
      result.push_back({segment.text, gUIkits::get_emoji_font_name()});
      continue;
    }
    const auto &text = segment.text;
    for (std::size_t cursor = 0; cursor < text.size();) {
      const auto cp = gUIkits::utf8_next_scalar(text, cursor);
      const auto *font = font_for(cp.value, mono);
      if (result.empty() || std::string_view(result.back().font) != font)
        result.push_back({{}, font});
      result.back().text.append(text, cp.byte_offset, cp.byte_length);
    }
  }
  return result;
}

constexpr std::pair<std::string_view, std::string_view> icons[] = {
    {"slider", "M2 7h10m5 0h5M2 17h5m5 0h10M17 7a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0M12 17a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0"},
    {"checkbox", "M4 4h16v16H4z M7 12l4 4 6-8"},
    {"switch", "M8 6h8a6 6 0 0 1 0 12H8A6 6 0 0 1 8 6M18 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0"},
    {"text", "M4 7V4h16v3M12 4v16M8 20h8"},
    {"input", "M2 6h20v12H2z M7 8v8"},
    {"button", "M7 6h10a6 6 0 0 1 0 12H7A6 6 0 0 1 7 6M8 12h8"},
    {"undo", "M9 4L3 10l6 6M3 10h12a5 5 0 1 1 0 10H9"},
    {"redo", "M15 4l6 6-6 6m6-6H9a5 5 0 1 0 0 10h6"},
    {"copy", "M8 8h12v13H8zM16 5V3H4v13h2"},
    {"delete", "M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7"},
    {"grid", "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z"},
    {"layers", "m12 2 10 5-10 5L2 7z M22 12l-10 5-10-5m20 5-10 5-10-5"},
    {"plus", "M12 5v14M5 12h14"},
    {"tree", "M3 3h6v5H3z M14 11h7v5h-7z M14 18h7v4h-7z M6 8v12h8M6 13h8"},
    {"code", "m8 6-5 6 5 6m8-12 5 6-5 6M14 3l-4 18"},
    {"search", "M17 10a7 7 0 1 0-14 0 7 7 0 0 0 14 0m-2 5 6 6"},
    {"close", "m6 6 12 12M18 6 6 18"},
    {"split", "M4 4h16v16H4zM4 12h16"},
    {"side", "M4 4h16v16H4zM12 4v16"},
    {"play", "M6 3l14 9-14 9z"},
    {"cursor", "M4 3l15 11-7 1-2 6z"},
    {"eye", "M1 12Q6 5 12 5Q18 5 23 12Q18 19 12 19Q6 19 1 12zm15 0a4 4 0 1 0-8 0 4 4 0 0 0 8 0"},
    {"expand", "M3 9V3h6m6 0h6v6M3 15v6h6m12-6v6h-6"},
    {"pin", "M16 3l5 5-3 1-1 5-3 3-3-3-6 6m5-7-3-3 3-3 5-1z"},
    {"database", "M4 5a8 3 0 1 0 16 0 8 3 0 1 0-16 0v14a8 3 0 1 0 16 0V5 M4 12a8 3 0 1 0 16 0"},
    {"zap", "m13 2-9 12h7l-1 8 10-12h-7z"},
    {"clock", "M22 12a10 10 0 1 0-20 0 10 10 0 0 0 20 0M12 6v6l4 2"},
    {"window", "M3 4h18v16H3zM3 9h18"},
    {"arrow", "M6 12h12m-5-5 5 5-5 5"},
    {"move", "M12 2v20M2 12h20M9 5l3-3 3 3m-6 14 3 3 3-3M5 9l-3 3 3 3m14-6 3 3-3 3"},
    {"refresh", "M20 8a8 8 0 0 0-14-2L3 9m0-6v6h6m-5 7a8 8 0 0 0 14 2l3-3m0 6v-6h-6"},
    {"check", "m5 12 4 4 10-10"}};

std::string_view widget_icon(std::string_view kind) {
  if (kind == "SettingRow" || kind == "ActionRow") return "slider";
  if (kind == "SignInForm") return "input";
  if (kind == "SectionHeader") return "text";
  if (kind == "LoadingState") return "clock";
  if (kind == "PanelRow" || kind == "Collapsible") return "split";
  if (kind == "Grid") return "grid";
  if (kind == "Tabs" || kind == "Accordion") return "layers";
  if (kind == "Sidebar" || kind == "Drawer" || kind == "SplitView") return "side";
  if (kind == "Checkbox") return "checkbox";
  if (kind == "Switch") return "switch";
  if (kind == "Slider") return "slider";
  if (kind == "Label") return "text";
  if (kind == "Input") return "input";
  if (kind == "Button" || kind == "Badge") return "button";
  if (kind == "Timer") return "clock";
  if (kind == "Action") return "zap";
  if (kind == "DataTable" || kind == "HttpClient") return "database";
  if (kind == "Panel") return "side";
  if (kind == "Chart") return "grid";
  return "window";
}

std::string press_label(const Json &item) { return item.value("label", ""); }

} // namespace

bool Rect::inside(float px, float py) const {
  return px >= x && px < right() && py >= y && py < bottom();
}

Rect Rect::inset(float x_space, float y_space) const {
  return {x + x_space, y + y_space, w - x_space * 2, h - y_space * 2};
}

Color rgb(unsigned value, float alpha) {
  return {((value >> 16) & 255) / 255.0f, ((value >> 8) & 255) / 255.0f, (value & 255) / 255.0f,
          alpha};
}

Workbench::Workbench(Project &project, Controls controls)
    : project_(project), s_(project.state), controls_(std::move(controls)) {
  collapsed_ = {"node:LoginWindow.ui.xml:loginRoot", "node:MainShell.ui.xml:shellTopBar",
                "doc:DeptManagePage.ui.xml", "node:UserEditDialog.ui.xml:modalRoot"};
}

void Workbench::shape(Rect r, Color fill, float radius, Color outline, float stroke) {
  if (r.w <= 0 || r.h <= 0)
    return;
  out_->draw_rect(r.x, r.y, r.w, r.h, std::min(radius, std::min(r.w, r.h) / 2),
                  gUIkits::Paint::solid(fill),
                  stroke > 0 ? gUIkits::Paint::solid(outline) : gUIkits::Paint::none(), stroke);
}

void Workbench::line(float x1, float y1, float x2, float y2, Color ink, float w) {
  out_->draw_line(x1, y1, x2, y2, gUIkits::Paint::solid(ink), w);
}

void Workbench::circle(float x, float y, float radius, unsigned ink) {
  if (radius > 0)
    out_->draw_circle(x, y, radius, gUIkits::Paint::solid(rgb(ink)), gUIkits::Paint::none(), 0);
}

void Workbench::icon(std::string_view name, Rect box, unsigned ink) {
  const auto it = std::find_if(std::begin(icons), std::end(icons),
                               [&](const auto &item) { return item.first == name; });
  if (it == std::end(icons))
    return;
  out_->save();
  out_->translate(box.x, box.y);
  out_->scale(box.w / 24, box.h / 24);
  out_->stroke_path(std::string(it->second), gUIkits::Paint::solid(rgb(ink)), 1.8f);
  out_->restore();
}

float Workbench::ui_font_size(float size) const {
  return std::max(8.0f * canvas_zoom_,
                  size + (s_.fonts.ui - FontSettings::default_ui) * canvas_zoom_);
}

float Workbench::width(std::string_view value, float size, bool bold, bool mono) const {
  float count = 0;
  for (const auto &r : runs(std::string(value), mono))
    count += controls_.measure(r.text, r.font, ui_font_size(size), bold);
  return count;
}

void Workbench::text(std::string_view value, Rect r, float size, unsigned ink, bool bold,
                     bool centered, bool mono) {
  if (value.empty() || r.w < 2 || r.h < 1)
    return;
  auto line = std::string(value.substr(0, value.find('\n')));
  auto extent = width(line, size, bold, mono);
  const float drawn_size = ui_font_size(size);
  if (extent > r.w) {
    std::vector<std::size_t> boundaries{0};
    for (std::size_t pos = 0; pos < line.size();) {
      gUIkits::utf8_next_scalar(line, pos);
      boundaries.push_back(pos);
    }
    auto i = boundaries.size() - 1;
    const float ellipsis = width("…", size, bold, mono);
    while (i > 0 &&
           width(std::string_view(line).substr(0, boundaries[i]), size, bold, mono) + ellipsis > r.w)
      --i;
    line.resize(boundaries[i]);
    line += "…";
    extent = width(line, size, bold, mono);
  }
  auto x = r.x + (centered ? std::max(0.0f, (r.w - extent) / 2) : 0);
  for (const auto &run : runs(line, mono)) {
    out_->draw_text(run.text, x, r.y + (r.h - drawn_size) / 2, run.font, drawn_size, bold, rgb(ink));
    x += controls_.measure(run.text, run.font, drawn_size, bold);
  }
}

void Workbench::label(std::string_view value, Rect r, float size, unsigned ink) {
  text(value, r, size, ink, false, false, true);
}

void Workbench::hit(Rect r, std::string name, std::function<void()> run, const Json *drag,
                    std::optional<Selection> widget) {
  r = intersect(r, clip_);
  if (r.w > 1 && r.h > 1)
    hits_.push_back({r, std::move(name), std::move(run), drag, std::move(widget)});
}

void Workbench::button(Rect r, std::string value, std::function<void()> run, unsigned fill,
                       unsigned ink, unsigned edge, float size, std::string name,
                       std::string_view glyph) {
  if (name.empty())
    name = value;
  shape(r, rgb(fill, fill ? 1 : 0), 5, rgb(edge), edge ? 1 : 0);
  if (run && r.inside(mouse_x_, mouse_y_) && clip_.inside(mouse_x_, mouse_y_))
    shape(r, rgb(0xffffff, .09f), 5);
  if (run && name == focus_)
    shape(r, rgb(0, 0), 5, rgb(cyan), 1.3f);
  if (!glyph.empty()) {
    const float x = value.empty() ? r.x + (r.w - 14) / 2 : r.x + 7;
    icon(glyph, {x, r.y + (r.h - 14) / 2, 14, 14}, ink);
    if (!value.empty())
      text(value, {r.x + 25, r.y, r.w - 27, r.h}, size, ink, true);
  } else
    text(value, r.inset(4, 0), size, ink, true, true);
  if (run)
    hit(r, std::move(name), std::move(run));
}

void Workbench::clip(Rect r, const std::function<void()> &draw) {
  const auto parent = clip_;
  clip_ = intersect(parent, r);
  if (clip_.w > 0 && clip_.h > 0) {
    out_->save();
    out_->clip_rect(clip_.x, clip_.y, clip_.w, clip_.h);
    draw();
    out_->restore();
  }
  clip_ = parent;
}

void Workbench::scrollbar(const ScrollArea &area) {
  const auto range = area.limit - area.minimum;
  if (range <= 0 || area.rect.h <= 0)
    return;
  const float thumb = std::min(area.rect.h,
      std::max(16.0f, area.rect.h * area.rect.h / (area.rect.h + range)));
  const auto offset = std::clamp((area.offset - area.minimum) / range, 0.0f, 1.0f);
  shape({area.rect.right() - 4, area.rect.y + (area.rect.h - thumb) * offset, 3, thumb},
        rgb(0x42494d), 2);
}

void Workbench::field(Field id, Rect r, std::string placeholder, bool boxed, float font_size) {
  if (boxed)
    shape(r, rgb(bg), 5, rgb(border), 1);
  const auto visible = intersect(clip_, r);
  if (visible.h + .1f < r.h || visible.w < 20)
    return;
  fields_[id] = {boxed ? visible.inset(7, 1) : visible, std::move(placeholder), font_size};
}

void Workbench::synchronize_selection() {
  const auto item = project_.selected();
  controls_.write(Rename, s_.selection.id);
  controls_.write(WidgetX, "");
  controls_.write(WidgetY, "");
  controls_.write(WidgetWidth, "");
  controls_.write(WidgetHeight, "");
  controls_.write(Classes, widget_classes(item));
  std::string key = "text";
  if (const auto first = item.child("property"))
    key = first.attribute("name").value();
  else if (std::string_view(item.name()) == "object")
    key = "baseUrl";
  controls_.write(PropertyName, key);
  controls_.write(PropertyValue, prop(item, key));
  controls_.write(BindName, key);
  controls_.write(BindValue, binding_value(item, key));
  const auto kind = widget_kind(item);
  controls_.write(SignalName, kind == "Slider" ? "onChange(value)" :
                              kind == "Checkbox" || kind == "Switch" ? "onChange(checked)" :
                              kind == "Input" || kind == "Select" ? "onChange(text)" : "onClick");
  controls_.write(Receiver, "$controller");
  controls_.write(Slot, "");
}

void Workbench::choose(std::string doc, std::string id) {
  const bool changed = doc != s_.selection.doc;
  project_.select(std::move(doc), std::move(id));
  if (changed) {
    s_.code = Code::Xml;
    s_.runtime_doc = s_.selection.doc;
    stage_scroll_x_ = 0;
    stage_scroll_.offset = 0;
    zoom_anchor_.reset();
  }
  inline_ = {{}, {}};
  inspector_.offset = 0;
  synchronize_selection();
}

void Workbench::choose_tab(Tab tab) {
  s_.tab = tab;
  inspector_.offset = 0;
}

void Workbench::toggle_palette() {
  s_.zen = false;
  s_.palette = !s_.palette;
  if (s_.palette && window_.w >= 740)
    controls_.focus(PaletteSearch);
}

void Workbench::live() {
  project_.toggle_live();
  inline_ = {{}, {}};
  if (s_.live && s_.dock == Dock::Full)
    s_.dock = Dock::Bottom;
}

void Workbench::quick_insert() {
  controls_.write(QuickSearch, "");
  s_.quick = true;
  controls_.focus(QuickSearch);
}

void Workbench::apply_item(const Json &item, Selection target) {
  if (project_.insert(item, std::move(target))) {
    choose_tab(Tab::Properties);
    s_.quick = false;
    synchronize_selection();
  }
}

std::vector<const Json *> Workbench::palette_matches(const std::string &query) const {
  std::vector<const Json *> matches;
  for (const auto &group : project_.catalog())
    for (const auto &item : group.at("items"))
      if (contains(item.value("label", "") + " " + item.value("kind", "") + " " +
                   item.value("desc", "") + " " + group.value("title", ""), query))
        matches.push_back(&item);
  return matches;
}

std::string Workbench::code_text() const {
  if (s_.code == Code::Types)
    return project_.types();
  if (s_.code == Code::Controller)
    return project_.controller();
  return project_.active().source;
}

void Workbench::edit_inline(Selection target) {
  const auto node = project_.node(target.doc, target.id);
  if (!node)
    return;
  inline_ = std::move(target);
  inline_key_ = !prop(node, "title").empty()         ? "title"
                : !prop(node, "placeholder").empty() ? "placeholder"
                                                     : "text";
  controls_.write(InlineText, prop(node, inline_key_));
  controls_.focus(InlineText);
}

void Workbench::paint(float width, float height, gUIkits::RenderCommandList &out) {
  out_ = &out;
  hits_.clear();
  stage_targets_.clear();
  drop_targets_.clear();
  fields_.fill({});
  outline_.rect = gallery_.rect = inspector_.rect = stage_scroll_.rect = {};
  frame_right_grip_ = frame_bottom_grip_ = frame_corner_grip_ = widget_size_grip_ = {};
  widget_size_target_.reset();
  shell_area_ = frame_titlebar_ = {};
  stage_frame_doc_.clear();
  window_ = {0, 0, width, height};
  clip_ = window_;
  shape(window_, rgb(bg));
  const Rect area{0, 40, width, std::max(0.0f, height - 65)};
  const float left = !s_.zen && width >= 740 ? std::min(260.0f, width * .22f) : 0;
  const float right = s_.inspector && !s_.zen && width >= 580
                          ? std::clamp(width * .3f, 244.f, 300.f) : 0;
  center_ = {left, area.y, std::max(10.0f, width - left - right), area.h};
  if (left > 0) {
    navigation({0, area.y, left, 40});
    Rect body{0, area.y + 40, left, area.h - 40};
    if (s_.palette) palette(body);
    else outline(body);
  }
  clip(center_, [&] {
    const bool drawer = s_.dock != Dock::Hidden;
    const float drawer_height = 80.0f + 8 * s_.fonts.editor_line_height();
    const float bottom = s_.dock == Dock::Bottom ? std::min(drawer_height, center_.h * .42f) : 0;
    const float side = s_.dock == Dock::Right ? center_.w * .44f : 0;
    const Rect design{center_.x, center_.y, center_.w - side, center_.h - bottom};
    if (s_.dock != Dock::Full)
      stage(design);
    if (drawer) {
      if (s_.dock == Dock::Full)
        code(center_);
      if (s_.dock == Dock::Bottom)
        code({center_.x, design.bottom(), center_.w, bottom});
      if (s_.dock == Dock::Right)
        code({design.right(), center_.y, side, center_.h});
    }
  });
  if (right > 0) {
    Rect panel{width - right, area.y, right, area.h};
    clip(panel, [&] { sidebar(panel); });
  }
  header({0, 0, width, 40});
  status({0, height - 25, width, 25});
  if (s_.font_settings_open)
    font_settings();
  else if (s_.quick)
    quick_dialog();
  if (drag_item_) {
    shape({mouse_x_ + 10, mouse_y_ + 8, 153, 23}, rgb(0x13322b), 5, rgb(cyan), 1);
    text(drag_item_->value("label", ""), {mouse_x_ + 15, mouse_y_ + 8, 143, 23}, 10, cyan);
  }
  if (widget_drag_ && widget_drag_->started)
    draw_widget_drag();
  out_ = nullptr;
}

void Workbench::header(Rect r) {
  shape(r, rgb(bg), 0, rgb(border), 1);
  icon("layers", {12, 9, 22, 22}, cyan);
  if (r.w > 610)
    text("ToadStudio", {42, 0, 110, r.h}, 15, white, true);
  const float step = r.w >= 875 ? 83 : 36;
  const float start = std::max(r.w > 610 ? 157.0f : 42.0f, (r.w - 3 * step) / 2);
  if (start > 315) {
    shape({151, 10, 44, 20}, rgb(0x192332), 4);
    text("XML", {151, 10, 44, 20}, 11, 0x85b7ff, true, true);
    const auto &doc = s_.selection.doc;
    text(project_.root(doc).attribute("title").as_string(doc.c_str()),
         {207, 0, start - 218, r.h}, 13, light, true);
  }
  const Dock docks[] = {Dock::Hidden, Dock::Bottom, Dock::Full};
  const char *glyphs[] = {"layers", "split", "code"};
  const int selected = s_.dock == Dock::Hidden ? 0 : s_.dock == Dock::Full ? 2 : 1;
  shape({start - 2, 5, 3 * step + 4, 30}, rgb(bg), 5, rgb(border), 1);
  for (int i = 0; i < 3; ++i)
    button({start + i * step, 7, step - 1, 26}, step > 40 ? mode_names[i] : "",
           [this, dock = docks[i]] {
             if (s_.live) live();
             s_.dock = dock;
           }, i == selected ? raised : bg, i == selected ? white : dim, 0, 12,
           mode_names[i], glyphs[i]);
  float x = r.right() - 8;
  const auto tool = [&](const char *name, const char *glyph, std::function<void()> run,
                        std::string caption = "", float w = 31, bool primary = false) {
    if (x - w < start + 3 * step + 7) return;
    x -= w;
    button({x, 7, w, 26}, caption, std::move(run), primary ? cyan : bg,
           primary ? bg : light, primary ? 0 : border, 12, name, glyph);
    x -= 5;
  };
  tool("Run preview", "play", [this] { live(); }, s_.live ? "Stop  F9" : "Run  F9", 97, true);
  tool("Toggle Inspector", "side", [this] { s_.inspector = !s_.inspector; s_.zen = false; });
  tool("Font settings", "", [this] {
    s_.font_settings_open = true;
    focus_ = "Decrease interface font size";
  }, "Aa", 38);
  tool("Zen mode", "expand", [this] { s_.zen = !s_.zen; });
  tool("Redo", "redo", [this] { if (project_.restore(false)) synchronize_selection(); });
  tool("Undo", "undo", [this] { if (project_.restore(true)) synchronize_selection(); });
}

void Workbench::navigation(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  const float w = (r.w - 20) / 3;
  shape(r.inset(8, 6), rgb(bg), 5, rgb(border), 1);
  button({10, r.y + 8, w, 24}, "", [this] { if (!s_.palette) toggle_palette(); },
         s_.palette ? raised : bg, light, 0, 12, "Widgets", "plus");
  button({10 + w, r.y + 8, w, 24}, "", [this] { if (s_.palette) toggle_palette(); },
         s_.palette ? bg : raised, light, 0, 12, "Project outline", "tree");
  button({10 + w * 2, r.y + 8, w, 24}, "", [this] { quick_insert(); },
         bg, light, 0, 12, "Quick insert", "search");
}

void Workbench::tree_rows(std::vector<TreeRow> &rows, const std::string &doc, Xml node, int depth,
                          std::string path) {
  const std::string tag = node.name();
  const std::string id = node.attribute("id").value();
  if (!id.empty() && (visual_widget(node) || tag == "object" || tag == "action")) {
    const auto type = tag == "action" ? "Action" : widget_kind(node);
    path = "node:" + doc + ":" + id;
    const bool viewport = std::string_view(type) == "Viewport";
    const bool has = static_cast<bool>(first_widget(node)) || viewport;
    const std::string label = tag == "object"   ? "NV  #" + id
                              : tag == "action" ? "ϟ  #" + id
                                                : std::string(type) + " #" + id;
    rows.push_back({depth,
                    path,
                    label,
                    tag == "action" ? prop(node, "shortcut") : "",
                    tag == "object"   ? amber
                    : tag == "action" ? mint
                    : container(node) ? cyan
                                      : light,
                    {doc, id},
                    has});
    if (collapsed_.count(path) && controls_.read(TreeSearch).empty())
      return;
    ++depth;
    if (viewport) {
      for (const auto &page : {std::string(user_page), std::string("DeptManagePage.ui.xml")}) {
        const auto target = project_.root(page);
        if (!target)
          continue;
        const auto key = "doc:" + page;
        rows.push_back({depth, key, target.attribute("class").value(), "", cyan, {page, ""}, true});
        if (!collapsed_.count(key) || !controls_.read(TreeSearch).empty())
          tree_rows(rows, page, target, depth + 1, key);
      }
    }
  }
  for (Xml child : node.children()) {
    const auto name = std::string_view(child.name());
    if (name == "nonvisual" || name == "actions" || name == "object" || name == "action" ||
        visual_widget(child))
      tree_rows(rows, doc, child, depth, path);
  }
}

void Workbench::outline(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  shape({r.x, r.y, r.w, 37}, rgb(bg));
  icon("tree", {r.x + 11, r.y + 10, 15, 15}, cyan);
  text("Project outline", {r.x + 32, r.y, r.w - 68, 36}, 15, white, true);
  button(
      {r.right() - 32, r.y + 7, 22, 23}, "", [this] { toggle_palette(); }, 0, dim, 0, 10,
      "Hide project tree", "close");
  field(TreeSearch, {r.x + 9, r.y + 46, r.w - 18, 27}, "Filter by name or ID...");
  const auto q = trim(controls_.read(TreeSearch));
  std::vector<TreeRow> rows;
  const auto project = project_.root("app.project.xml");
  rows.push_back({0,
                  "root:project",
                  project.attribute("name").value(),
                  "",
                  white,
                  {"app.project.xml", ""},
                  true});
  const auto append_group = [&](std::string key, std::string title, const char *element,
                                unsigned ink) {
    const auto part = project.child(element);
    if (!part)
      return;
    rows.push_back({1, key, std::move(title), "", ink, {{}, {}}, true});
    if (collapsed_.count(key) && q.empty())
      return;
    for (auto candidate : part.children()) {
      const std::string name = candidate.attribute("src").value();
      const auto root = project_.root(name);
      if (!root)
        continue;
      const std::string doc_key = "doc:" + name;
      std::string label = candidate.attribute("id").value();
      if (std::string_view(element) == "modules")
        label = root.attribute("id").as_string(label.c_str());
      if (label.empty())
        label = name;
      rows.push_back({2,
                      doc_key,
                      label,
                      candidate.attribute("entry") ? "Entry" : "",
                      light,
                      {name, ""},
                      true});
      if (!collapsed_.count(doc_key) || !q.empty())
        tree_rows(rows, name, root, 3, doc_key);
    }
  };
  if (!collapsed_.count("root:project") || !q.empty()) {
    append_group("group:modules", "DataModules", "modules", amber);
    append_group("group:windows", "Windows & Viewports", "windows", cyan);
    append_group("group:modals", "Modal Dialogs", "modals", 0xc4b5fd);
  }
  if (!q.empty())
    rows.erase(
        std::remove_if(rows.begin(), rows.end(),
                       [&](const TreeRow &row) { return !contains(row.label + " " + row.key, q); }),
        rows.end());
  outline_.rect = {r.x + 5, r.y + 82, r.w - 10, r.h - 87};
  constexpr float row_height = 27;
  constexpr float row_font = 14;
  outline_.limit = std::max(0.0f, rows.size() * row_height - outline_.rect.h);
  outline_.offset = std::clamp(outline_.offset, 0.0f, outline_.limit);
  clip(outline_.rect, [&] {
    float y = outline_.rect.y - outline_.offset;
    for (const auto &row : rows) {
      const Rect cell{outline_.rect.x, y, outline_.rect.w - 5, row_height - 1};
      y += row_height;
      if (intersect(cell, outline_.rect).h <= 0)
        continue;
      const bool selected = row.key.rfind("doc:", 0) == 0
                                ? s_.selection.doc == row.selection.doc
                                : !row.selection.doc.empty() &&
                                      s_.selection.doc == row.selection.doc &&
                                      s_.selection.id == row.selection.id;
      const auto fill = selected ? 0x12322d : cell.inside(mouse_x_, mouse_y_) ? raised : 0;
      if (fill)
        shape(cell, rgb(fill), 5, rgb(0x166f60), selected ? 1 : 0);
      const auto x = cell.x + 8 + row.depth * 12.5f;
      if (row.expandable)
        label(collapsed_.count(row.key) ? "›" : "⌄", {x, cell.y, 12, cell.h}, 14, dim);
      const Rect node_area{x + 15, cell.y, std::max(0.0f, cell.right() - x - 19), cell.h};
      text(row.label, node_area, row_font, row.ink, selected);
      if (!row.detail.empty()) {
        const float at =
            std::min(cell.right() - 40, node_area.x + width(row.label, row_font, selected, false) + 7);
        shape({at, cell.y + 5, 37, 16}, rgb(raised), 3);
        label(row.detail, {at + 3, cell.y + 5, 32, 16}, 11, dim);
      }
      if (!row.selection.doc.empty()) {
        hit(cell, "Select " + row.key,
            [this, row] { choose(row.selection.doc, row.selection.id); });
        if (container(project_.node(row.selection.doc, row.selection.id)))
          drop_targets_.push_back({intersect(cell, outline_.rect), row.selection, true});
      }
      if (row.expandable)
        hit({x - 2, cell.y, row.selection.doc.empty() ? cell.w - (x - cell.x) : 16, cell.h},
            "Expand " + row.key, [this, key = row.key] {
              if (!collapsed_.erase(key))
                collapsed_.insert(key);
            });
    }
  });
  scrollbar(outline_);
}

void Workbench::sidebar(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  const Tab tabs[] = {Tab::Properties, Tab::Style, Tab::Signals};
  const char *titles[] = {"Widget", "Style", "Signals"};
  const char *glyphs[] = {"slider", "layers", "zap"};
  shape({r.x + 8, r.y + 6, r.w - 16, 28}, rgb(bg), 5, rgb(border), 1);
  const float step = (r.w - 20) / 3;
  for (int i = 0; i < 3; ++i) {
    const auto tab = tabs[i];
    button({r.x + 10 + i * step, r.y + 8, step, 24}, step >= 82 ? titles[i] : "",
           [this, tab] { choose_tab(tab); }, s_.tab == tab ? raised : bg,
           s_.tab == tab ? white : dim, 0, 12, titles[i], glyphs[i]);
  }
  const auto item = project_.selected();
  const Rect top{r.x + 13, r.y + 46, r.w - 26, 70};
  text("WIDGET", {top.x, top.y, top.w, 17}, 11, dim, true);
  if (item) {
    const std::string role = std::string(std::string_view(item.name()) == "action" ? "Action" : widget_kind(item));
    shape({top.x, top.y + 25, 32, 32}, rgb(0x182022), 6, rgb(border), 1);
    icon(widget_icon(role), {top.x + 8, top.y + 33, 16, 16}, cyan);
    text(role, {top.x + 42, top.y + 21, top.w - 104, 20}, 14, white, true);
    field(Rename, {top.x + 42, top.y + 45, top.w - 78, 26}, "Widget ID");
    button({top.right() - 30, top.y + 45, 30, 26}, "", [this] { field_submit(Rename); },
           bg, cyan, border, 12, "Rename widget", "check");
    button({top.right() - 61, top.y + 19, 27, 23}, "", [this] {
      if (project_.duplicate()) synchronize_selection();
    }, pane, dim, 0, 12, "Duplicate widget", "copy");
    button({top.right() - 29, top.y + 19, 27, 23}, "", [this] {
      if (project_.remove()) synchronize_selection();
    }, pane, dim, 0, 12, "Delete widget", "delete");
  }
  inspector_.rect = {r.x + 12, r.y + 134, r.w - 24, r.h - 141};
  if (!item)
    inspector_.limit = 0;
  else if (s_.tab != Tab::Properties)
    inspector_.limit = std::max(0.0f, 640 - inspector_.rect.h);
  inspector_.offset = std::clamp(inspector_.offset, 0.0f, inspector_.limit);
  clip(inspector_.rect, [&] {
    const Rect body{inspector_.rect.x, inspector_.rect.y - inspector_.offset, inspector_.rect.w,
                    645};
    if (!item)
      label("Select a widget", {body.x + 8, body.y + 17, body.w - 16, 28});
    else if (s_.tab == Tab::Style)
      style_inspector(body);
    else if (s_.tab == Tab::Properties)
      property_inspector(body);
    else
      signal_inspector(body);
  });
  scrollbar(inspector_);
}

void Workbench::style_inspector(Rect r) {
  if (!visual_widget(project_.selected())) {
    label("非可视组件使用属性与信号槽面板", {r.x + 8, r.y + 8, r.w - 16, 28}, 11, dim);
    button({r.x + 8, r.y + 45, r.w - 16, 30}, "查看属性", [this] { choose_tab(Tab::Properties); });
    return;
  }
  const char *names[] = {"Default", "hover:", "dark:"};
  shape({r.x, r.y, r.w, 31}, rgb(bg), 8, rgb(border), 1);
  for (int i = 0; i < 3; ++i) {
    button(
        {r.x + 4 + i * (r.w - 5) / 3, r.y + 4, (r.w - 12) / 3, 23}, names[i],
        [this, variant = std::string(variants[i])] { s_.variant = variant; },
        s_.variant == variants[i] ? indigo : bg, s_.variant == variants[i] ? white : dim, 0, 13);
  }
  const auto item = project_.selected();
  const auto value = std::string(widget_classes(item));
  std::map<std::string, std::string> groups;
  std::vector<std::string> default_tokens;
  std::istringstream tokens(value);
  for (std::string token; tokens >> token;) {
    const auto colon = token.find(':');
    if (colon == std::string::npos)
      default_tokens.push_back(token);
    if ((colon == std::string::npos && s_.variant.empty()) ||
        (colon != std::string::npos && token.substr(0, colon) == s_.variant)) {
      const auto group = token_group(token);
      if (!group.empty())
        groups[group] = colon == std::string::npos ? token : token.substr(colon + 1);
    }
  }
  const auto panel = [&](float y, float h, std::string title) {
    const Rect box{r.x, r.y + y, r.w, h};
    shape(box, rgb(bg), 11, rgb(border), 1);
    text(title, {box.x + 10, box.y + 7, box.w - 20, 20}, 14, white, true);
    return box;
  };
  const auto flow = panel(44, 145, "↕ Flex / Grid 布局与间距");
  const float ow = (flow.w - 26) / 3;
  const char *flow_title[] = {"⇄ Row", "↕ Col", "▤ Grid"};
  for (int i = 0; i < 3; ++i) {
    const bool selected =
        i == 2 ? groups["display"] == "grid"
               : groups["display"] != "grid" &&
                     (i == 0 ? groups["axis"] == "flex-row" : groups["axis"] != "flex-row");
    button(
        {flow.x + 10 + i * (ow + 3), flow.y + 34, ow, 24}, flow_title[i],
        [this, i] {
          project_.set_style_group("display", i == 2 ? "grid" : "flex");
          if (i != 2)
            project_.set_style_group("axis", i == 0 ? "flex-row" : "flex-col");
          synchronize_selection();
        },
        selected ? 0x104059 : pane, selected ? cyan : dim, selected ? cyan : border, 13);
  }
  const auto align = [&](std::string group, std::string token, std::vector<std::string> values,
                         Rect box) {
    if (token.empty())
      token = values.front();
    button(
        box, token + "  ▾",
        [this, group, token, values] {
          const auto it = std::find(values.begin(), values.end(), token);
          const auto next = it == values.end() || it + 1 == values.end() ? values.begin() : it + 1;
          project_.set_style_group(group, *next);
          synchronize_selection();
        },
        pane, light, border, 12);
  };
  align("items", groups["items"], {"items-stretch", "items-start", "items-center", "items-end"},
        {flow.x + 10, flow.y + 67, (r.w - 26) / 2, 24});
  align("justify", groups["justify"],
        {"justify-start", "justify-center", "justify-end", "justify-between"},
        {flow.x + (r.w + 6) / 2, flow.y + 67, (r.w - 26) / 2, 24});
  const auto knob = [&](std::string group, std::string prefix, std::string shown, Rect box,
                        int default_value, int high) {
    int current = default_value;
    auto found = groups.find(group);
    if (found != groups.end() && found->second.find(prefix) == 0) {
      try {
        current = std::stoi(found->second.substr(prefix.size()));
      } catch (...) {
      }
    }
    current = std::clamp(current, 0, high);
    label(shown, {box.x, box.y, box.w - 100, box.h}, 13, dim);
    button(
        {box.right() - 93, box.y, 22, box.h}, "−",
        [this, group, prefix, current] {
          project_.set_style_group(group, prefix + std::to_string(std::max(0, current - 1)));
          synchronize_selection();
        },
        pane, light, border, 12);
    text(std::to_string(current * 4) + "px", {box.right() - 66, box.y, 37, box.h}, 12, cyan, true,
         true, true);
    button(
        {box.right() - 22, box.y, 22, box.h}, "+",
        [this, group, prefix, current, high] {
          project_.set_style_group(group, prefix + std::to_string(std::min(high, current + 1)));
          synchronize_selection();
        },
        pane, light, border, 12);
  };
  knob("gap", "gap-", "间距 Gap", {flow.x + 11, flow.y + 107, flow.w - 22, 25}, 0, 30);

  const auto padding = panel(202, 112, "内边距槽位裂变 (Padding)");
  const std::string positions[] = {"Top", "Right", "Bottom", "Left"};
  const std::string keys[] = {"pt", "pr", "pb", "pl"};
  const auto st = style(item, 1, false);
  const auto dw = (padding.w - 26) / 4;
  for (int i = 0; i < 4; ++i) {
    const float x = padding.x + 10 + i * (dw + 2);
    shape({x, padding.y + 36, dw, 65}, rgb(pane), 5, rgb(border), 1);
    text(positions[i], {x, padding.y + 39, dw, 15}, 12, dim, false, true);
    const auto px = static_cast<int>(std::lround(st.padding[i]));
    button(
        {x + 4, padding.y + 56, dw - 8, 18}, std::to_string(px) + "  ▾",
        [this, key = keys[i], px] {
          const auto next = px >= 32 ? 0 : px + 4;
          project_.set_style_group(key, key + "-[" + std::to_string(next) + "px]");
          synchronize_selection();
        },
        bg, cyan, border, 12);
    label(keys[i], {x + 10, padding.y + 78, dw - 12, 17}, 11, dim);
  }

  const auto palette = panel(327, 119, "背景色盘 & 圆角");
  const std::string ds[] = {"rounded-none", "rounded-sm", "rounded-md",
                            "rounded-lg",   "rounded-xl", "rounded-full"};
  button(
      {palette.x + 10, palette.y + 33, palette.w - 20, 21},
      groups["radius"].empty() ? "rounded-none  ▾" : groups["radius"] + "  ▾",
      [this, ds, current = groups["radius"]] {
        auto it = std::find(std::begin(ds), std::end(ds), current);
        project_.set_style_group("radius",
                                 it == std::end(ds) || ++it == std::end(ds) ? ds[0] : *it);
        synchronize_selection();
      },
      pane, 0xc2b8ff, border, 12);
  const char *swatches[] = {"slate-950",  "slate-900", "slate-800",  "slate-700",   "indigo-600",
                            "indigo-500", "cyan-600",  "sky-600",    "emerald-700", "emerald-600",
                            "amber-600",  "rose-600",  "violet-600", "white"};
  const float square = (r.w - 41) / 7;
  for (int i = 0; i < 14; ++i) {
    const Rect swatch{palette.x + 10 + i % 7 * (square + 3), palette.y + 62 + i / 7 * 23, square,
                      18};
    const auto key = "bg-" + std::string(swatches[i]);
    shape(swatch, class_color(swatches[i], rgb(raised)), 4,
          rgb(groups["background"] == key ? white : border), groups["background"] == key ? 2 : 1);
    hit(swatch, key, [this, key] {
      project_.set_style_group("background", key);
      synchronize_selection();
    });
  }
  label("Raw tw=\"…\" · 保留自定义类", {r.x + 3, r.y + 456, r.w - 6, 24}, 13, cyan);
  field(Classes, {r.x, r.y + 484, r.w, 59}, "Tailwind classes");
  button(
      {r.right() - 84, r.y + 551, 84, 26}, "应用样式", [this] { field_submit(Classes); }, raised,
      cyan);
}

void Workbench::property_inspector(Rect r) {
  const auto item = project_.selected();
  float y = r.y;
  const auto section = [&](const char *name) {
    line(r.x, y, r.right(), y, rgb(border));
    text(name, {r.x + 2, y, r.w - 4, 34}, 13, white, true);
    y += 34;
  };
  const auto kit = widget_catalog(item);
  if (kit != Catalog::Native) {
    section(catalog_name(kit));
    const auto choice = [&](const char *name, std::string value,
                            const std::vector<std::string> &options, auto set) {
      text(name, {r.x, y, r.w * .36f, 26}, 12, dim);
      const auto current = std::find(options.begin(), options.end(), value);
      const auto next = current == options.end() || current + 1 == options.end()
                            ? options.front() : *(current + 1);
      button({r.x + r.w * .37f, y, r.w * .63f, 26}, value + "  ›", [this, set, next] {
        if (set(next)) synchronize_selection();
      }, bg, light, border, 12, std::string("Change ") + name);
      y += 32;
    };
    choice("Theme", document_theme(project_.root(s_.selection.doc), kit), theme_options(kit),
           [this, kit](const auto &v) { return project_.set_theme(kit, v); });
    const auto &variants = variant_options(kit, widget_kind(item));
    if (!variants.empty())
      choice("Variant", item.attribute("variant").as_string(variants.front().c_str()), variants,
             [this](const auto &v) { return project_.set_appearance("variant", v); });
    if (widget_kind(item) == "Button")
      choice("Size", item.attribute("size").as_string("md"), {"sm", "md", "lg"},
             [this](const auto &v) { return project_.set_appearance("size", v); });
    y += 7;
  }
  if (widget_kind(item) == "Tabs" || widget_kind(item) == "Accordion") {
    section(widget_kind(item) == "Tabs" ? "Pages" : "Sections");
    const auto initial = project_.active_page(item, false);
    const auto current = project_.active_page(item, true);
    for (auto child : widgets(item)) {
      const auto id = std::string(child.attribute("id").value());
      auto title = prop(child, "title");
      button({r.x, y, r.w - 81, 26}, title.empty() ? id : title,
             [this, id] { choose(s_.selection.doc, id); }, bg, child == current ? cyan : light,
             border, 12, "Edit " + id);
      button({r.right() - 76, y, 76, 26}, child == initial ? "Start" : "Set start",
             [this, id] { if (project_.set_initial_page(id)) synchronize_selection(); },
             child == initial ? 0x13352f : bg, child == initial ? cyan : dim,
             border, 11, "Start on " + id);
      y += 32;
    }
  }
  if (widget_size_target_) {
    section("Layout");
    const auto &target = *widget_size_target_;
    const auto &box = target.area;
    const float zoom = s_.zoom / 100.f;
    const float values[] = {(box.x - shell_area_.x - zoom) / target.scale,
                            (box.y - frame_titlebar_.bottom()) / target.scale,
                            box.w / target.scale, box.h / target.scale};
    const char *keys[] = {"X", "Y", "W", "H"};
    for (int i = 0; i < 4; ++i) {
      const float w = (r.w - 8) / 2;
      const Rect cell{r.x + (i % 2) * (w + 8), y + (i / 2) * 32, w, 26};
      shape(cell, rgb(bg), 4, rgb(border), 1);
      text(keys[i], cell.inset(8, 0), 11, dim);
      const auto value = std::to_string(std::lround(values[i]));
      const Rect area{cell.x + 29, cell.y + 1, w - 32, cell.h - 2};
      constexpr Field dimensions[] = {WidgetX, WidgetY, WidgetWidth, WidgetHeight};
      field(dimensions[i], area, value, false, ui_font_size(12));
    }
    y += 72;
    const auto offset = widget_offset(item);
    if (offset.x || offset.y) {
      button({r.x, y, r.w, 25}, "Reset position", [this] {
        if (project_.position_widget(s_.selection, {})) synchronize_selection();
      }, bg, cyan, border, 12);
      y += 32;
    }
  }
  section("Content");
  field(PropertyName, {r.x, y, r.w * .34f, 27}, "Property");
  field(PropertyValue, {r.x + r.w * .34f + 6, y, r.w * .66f - 42, 27}, "Value");
  button({r.right() - 30, y, 30, 27}, "", [this] { field_submit(PropertyValue); },
         bg, cyan, border, 12, "Apply property", "check");
  y += 38;
  button({r.x, y, r.w, 27}, "Open style editor", [this] { choose_tab(Tab::Style); },
         cyan, bg, 0, 12);
  y += 42;
  section("General");
  for (auto child : item.children("property")) {
    const auto key = std::string(child.attribute("name").value());
    const auto value = std::string(child.attribute("value").value());
    if (key == "checked" || key == "showValue" || key == "open") {
      const bool on = value != "false";
      text(key == "checked" ? "Checked" : key == "open" ? "Open" : "Show value", {r.x, y, r.w - 50, 26}, 12, dim);
      shape({r.right() - 34, y + 4, 34, 18}, rgb(on ? cyan : raised), 9);
      circle(r.right() - (on ? 9 : 25), y + 13, 6, on ? bg : dim);
      hit({r.x, y, r.w, 26}, "Toggle " + key, [this, key, on] {
        if (project_.property(key, on ? "false" : "true")) synchronize_selection();
      });
      y += 32;
      continue;
    }
    const auto title = key == "min" ? "Minimum" : key == "max" ? "Maximum" :
                       key == "text" ? "Label" : key == "value" ? "Value" :
                       key == "step" ? "Step" : key.c_str();
    text(title, {r.x, y, r.w * .39f, 26}, 12, dim);
    const Rect cell{r.x + r.w * .4f, y, r.w * .6f, 26};
    shape(cell, rgb(bg), 4, rgb(cell.inside(mouse_x_, mouse_y_) ? cyan : border), 1);
    label(value, cell.inset(8, 0), 12, light);
    hit({r.x, y, r.w, 26}, "Edit property " + key, [this, key, value] {
      controls_.write(PropertyName, key);
      controls_.write(PropertyValue, value);
      inspector_.offset = 0;
      controls_.focus(PropertyValue);
    });
    y += 32;
  }
  y += 10;
  section("Bindings");
  for (auto child : item.children("bind")) {
    const auto key = std::string(child.attribute("property").value());
    const auto value = std::string(child.attribute("expr").value());
    label(key, {r.x, y, 76, 24}, 11, mint);
    label(value, {r.x + 81, y, r.w - 84, 24}, 11, light);
    hit({r.x, y, r.w, 24}, "Edit binding " + key, [this, key, value] {
      controls_.write(BindName, key);
      controls_.write(BindValue, value);
      controls_.focus(BindValue);
    });
    y += 26;
  }
  field(BindName, {r.x, y, r.w, 26}, "Property");
  field(BindValue, {r.x, y + 32, r.w - 63, 26}, "Expression");
  button({r.right() - 57, y + 32, 57, 26}, "Bind", [this] { field_submit(BindValue); },
         raised, light, border, 12);
  y += 74;
  const auto link = item.attribute("action");
  const auto modal = item.attribute("modal");
  if (link || modal) {
    label(link ? "Action → " + std::string(link.value()) : "Modal → " + std::string(modal.value()),
          {r.x, y, r.w, 25}, 11, mint);
    y += 30;
  }
  if (visual_widget(item)) {
    section("Structure");
    const float w = (r.w - 12) / 4;
    const auto action = [&](int i, const char *title, std::function<bool()> run) {
      button({r.x + i * (w + 4), y, w, 26}, title, [this, run] {
        if (run()) synchronize_selection();
      }, raised, light, border, 11);
    };
    action(0, "Wrap", [this] { return project_.wrap_row(); });
    action(1, "Axis", [this] { return project_.toggle_axis(); });
    action(2, "Up", [this] { return project_.move(-1); });
    action(3, "Down", [this] { return project_.move(1); });
    y += 32;
  }
  inspector_.limit = std::max(0.f, y - r.y - inspector_.rect.h + 6);
}

void Workbench::signal_inspector(Rect r) {
  text("信号槽连接 (Signals & Slots)", {r.x + 3, r.y, r.w - 6, 25}, 14, white, true);
  float y = r.y + 30;
  const auto doc = project_.root(s_.selection.doc);
  std::size_t index = 0;
  for (auto link : doc.child("connections").children("connection")) {
    const auto current = index++;
    if (s_.selection.id != link.attribute("sender").value() &&
        s_.selection.id != link.attribute("receiver").value())
      continue;
    shape({r.x, y, r.w, 48}, rgb(bg), 8, rgb(border), 1);
    label(link.attribute("signal").value(), {r.x + 8, y + 4, r.w - 40, 18}, 10, cyan);
    label(std::string(link.attribute("receiver").value()) + " → " + link.attribute("slot").value(),
          {r.x + 8, y + 24, r.w - 38, 18}, 10, light);
    button(
        {r.right() - 30, y + 6, 23, 23}, "",
        [this, current] { project_.delete_connection(current); }, raised, dim, 0, 10,
        "Remove connection " + std::to_string(current), "close");
    y += 54;
    if (y >= r.y + 245)
      break;
  }
  if (y == r.y + 30) {
    label("该组件暂无信号槽连接", {r.x + 8, y, r.w - 16, 26});
    y += 35;
  }
  field(SignalName, {r.x, y, r.w, 26}, "信号，例如 onClick");
  field(Receiver, {r.x, y + 33, r.w, 26}, "接收者，例如 $controller");
  field(Slot, {r.x, y + 66, r.w, 26}, "槽函数，例如 handleClick()");
  button({r.x, y + 102, 93, 27}, "+ 添加连接", [this] { field_submit(Slot); }, 0x103c53, cyan);
  button(
      {r.x + 102, y + 102, std::min(148.0f, r.w - 102), 27}, "跳转到 .toad 槽",
      [this] { project_.jump_slot(); }, 0x262950, light, border, 11, "Jump to controller", "zap");
}

void Workbench::palette(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  const float w = (r.w - 20) / 3;
  for (int i = 0; i < 3; ++i) {
    const auto kit = static_cast<Catalog>(i);
    const bool selected = s_.catalog == kit;
    button({r.x + 9 + i * w, r.y + 6, w - 2, 26}, catalog_name(kit), [this, kit] {
      s_.catalog = kit;
      gallery_.offset = 0;
      controls_.write(PaletteSearch, "");
    }, selected ? 0x13352f : bg, selected ? cyan : dim, selected ? 0x216052 : border,
       r.w < 215 ? 10 : 12, std::string("Catalog ") + catalog_name(kit));
  }
  field(PaletteSearch, {r.x + 10, r.y + 41, r.w - 20, 26}, "Search widgets...");
  const auto query = trim(controls_.read(PaletteSearch));
  const auto matches = palette_matches(query);
  gallery_.rect = {r.x + 9, r.y + 74, r.w - 12, r.h - 77};
  clip(gallery_.rect, [&] {
    float y = gallery_.rect.y - gallery_.offset;
    if (matches.empty())
      text("No matching widgets", {gallery_.rect.x, y, gallery_.rect.w, 34}, 12, dim);
    for (const auto &group : project_.catalog()) {
      const auto id = group.value("id", "");
      const bool open = !collapsed_.count(id) || !query.empty();
      const auto &items = group.at("items");
      const auto matched = [&](const Json &item) {
        return std::find(matches.begin(), matches.end(), &item) != matches.end();
      };
      if (std::none_of(items.begin(), items.end(), matched)) continue;
      const Rect category{gallery_.rect.x, y, gallery_.rect.w - 7, 31};
      auto title = group.value("title", "");
      for (char &c : title)
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
      text(title, category.inset(3, 0), 11, dim, true);
      text(open ? "−" : "+", {category.right() - 17, y, 17, 31}, 13, faint);
      hit(category, "Category " + id, [this, id] {
        if (!collapsed_.erase(id)) collapsed_.insert(id);
        gallery_.offset = 0;
      });
      y += 31;
      if (!open) continue;
      const bool detailed = id == "composites" || id == "nonvisual";
      const int columns = detailed || category.w < 202 ? 1 : 2;
      const float w = (category.w + 4) / columns - 4;
      const float step = detailed ? 51 : 35;
      int index = 0;
      for (const auto &item : items) {
        if (!matched(item)) continue;
        const Rect card{category.x + (index % columns) * (w + 4),
                        y + (index / columns) * step, w, step - 4};
        ++index;
        if (intersect(card, gallery_.rect).h <= 0) continue;
        const bool hover = card.inside(mouse_x_, mouse_y_);
        shape(card, rgb(hover ? raised : 0x171a1d), 4, rgb(hover ? faint : border), 1);
        icon(widget_icon(item.value("kind", "")), {card.x + 8, card.y + (card.h - 14) / 2, 14, 14},
             hover ? cyan : dim);
        auto caption = press_label(item);
        if (const auto pos = caption.find(" ("); pos != std::string::npos)
          caption.resize(pos);
        if (item.value("kind", "") == "PanelRow") caption = "Row";
        if (item.value("kind", "") == "PanelCol") caption = "Column";
        text(caption, {card.x + 29, card.y + (detailed ? 3 : 0), w - 32, detailed ? 22 : card.h},
             12, light, detailed);
        if (detailed)
          text(item.value("desc", ""), {card.x + 29, card.y + 24, w - 34, 18}, 11, dim);
        hit(card, "Insert " + item.value("kind", ""),
            [this, item = &item] { apply_item(*item, s_.selection); }, &item);
      }
      y += ((index + columns - 1) / columns) * step + 4;
    }
    gallery_.limit = std::max(0.f, y + gallery_.offset - gallery_.rect.bottom());
    gallery_.offset = std::clamp(gallery_.offset, 0.f, gallery_.limit);
  });
  scrollbar(gallery_);
}

void Workbench::quick_dialog() {
  hits_.clear();
  for (int i = 0; i < FieldCount; ++i)
    if (i != QuickSearch)
      fields_[i] = {};
  shape(window_, rgb(0, .40f));
  const float w = std::min(480.0f, window_.w - 36);
  const Rect r{(window_.w - w) / 2, 90, w, 267};
  shape(r, rgb(pane), 13, rgb(border), 1);
  text("Quick insert", {r.x + 14, r.y + 6, w - 60, 27}, 16, white, true);
  button(
      {r.right() - 36, r.y + 8, 26, 24}, "", [this] { s_.quick = false; }, raised, dim, border, 11,
      "Close quick insert", "close");
  field(QuickSearch, {r.x + 12, r.y + 38, w - 24, 28}, "Search widgets and press Enter...");
  const auto list = palette_matches(controls_.read(QuickSearch));
  if (list.empty())
    label("No matching widgets", {r.x + 15, r.y + 78, r.w - 30, 30});
  for (int i = 0; i < std::min(6, static_cast<int>(list.size())); ++i) {
    button(
        {r.x + 12, r.y + 76 + i * 30, w - 24, 26}, press_label(*list[i]),
        [this, item = list[i]] { apply_item(*item, s_.selection); }, i == 0 ? 0x14352f : bg,
        i == 0 ? cyan : light, border);
  }
}

void Workbench::close_font_settings() {
  s_.font_settings_open = false;
  focus_ = "Font settings";
}

void Workbench::font_settings() {
  hits_.clear();
  fields_.fill({});
  shape(window_, rgb(0, .48f));
  const float w = std::min(448.0f, window_.w - 28);
  const Rect panel{(window_.w - w) / 2, std::max(8.0f, (window_.h - 368) / 2), w, 368};
  const auto inner = panel.inset(18, 0);
  shape(panel, rgb(pane), 12, rgb(0x41617c), 1);
  text("字体设置", {inner.x, panel.y + 12, inner.w - 48, 32}, 18, white, true);
  button(
      {inner.right() - 30, panel.y + 13, 30, 30}, "", [this] { close_font_settings(); },
      raised, light, border, 13, "Close font settings", "close");

  struct Option {
    const char *label;
    const char *name;
    int FontSettings::*value;
    int min, max;
  };
  const Option options[] = {
      {"界面字号", "interface font size", &FontSettings::ui, FontSettings::min_ui,
       FontSettings::max_ui},
      {"源码字号", "editor font size", &FontSettings::editor, FontSettings::min_editor,
       FontSettings::max_editor},
      {"源码行高", "editor line spacing", &FontSettings::gap, FontSettings::min_gap,
       FontSettings::max_gap},
  };
  float y = panel.y + 56;
  for (const auto &option : options) {
    const Rect row{inner.x, y, inner.w, 41};
    shape(row, rgb(bg), 6, rgb(border), 1);
    text(option.label, {row.x + 12, y, row.w - 188, row.h}, 14, light);
    const int current = s_.fonts.*option.value;
    const auto change = [this, option](int delta) {
      auto &value = s_.fonts.*option.value;
      value = std::clamp(value + delta, option.min, option.max);
    };
    const int displayed = option.value == &FontSettings::gap ? s_.fonts.editor_line_height()
                                                             : current;
    text(std::to_string(displayed) + " px", {row.right() - 126, y, 76, row.h}, 14, white,
         false, true, true);
    button(
        {row.right() - 168, y + 5, 32, 31}, "−", [change] { change(-1); }, raised,
        current == option.min ? dim : light, border, 16, std::string("Decrease ") + option.name);
    button(
        {row.right() - 42, y + 5, 32, 31}, "+", [change] { change(1); }, raised,
        current == option.max ? dim : light, border, 16, std::string("Increase ") + option.name);
    y += 48;
  }

  const Rect sample{inner.x, panel.y + 204, inner.w, 104};
  shape(sample, rgb(bg), 6, rgb(border), 1);
  clip(sample.inset(10, 5), [&] {
    const float size = static_cast<float>(s_.fonts.editor);
    const float line = static_cast<float>(s_.fonts.editor_line_height());
    const float top = sample.y + (sample.h - line - size) / 2;
    out_->draw_text("<Button id=\"btnSync\">", sample.x + 12, top, "NedMono", size, false,
                    rgb(white));
    out_->draw_text("  <!-- 同步成员 -->", sample.x + 12, top + line, "NedMono", size, false,
                    rgb(dim));
  });
  button(
      {inner.x, panel.y + 322, 118, 31}, "恢复默认", [this] { s_.fonts = {}; },
      raised, light, border, 13, "Reset fonts");
  button(
      {inner.right() - 82, panel.y + 322, 82, 31}, "完成", [this] { close_font_settings(); },
      indigo, white, 0, 13, "Done with font settings");
}

void Workbench::code(Rect r) {
  constexpr float header_height = 36;
  shape(r, rgb(bg), 0, rgb(border), 1);
  shape({r.x, r.y, r.w, header_height}, rgb(pane), 0, rgb(border), 1);
  const auto stem = s_.selection.doc.substr(0, s_.selection.doc.size() - 4);
  const auto klass = std::string(project_.root(s_.selection.doc).attribute("class").value());
  const std::string names[] = {s_.selection.doc,
                               s_.selection.doc == "app.project.xml" ? "app.router.d.toad"
                                                                     : stem + ".d.toad",
                               klass.empty() ? stem + ".toad" : klass + ".toad"};
  const bool show_sync = r.w >= 620;
  const float tab_limit = std::max(0.0f, r.w - (show_sync ? 218 : 103)) / 3;
  float x = r.x + 8;
  for (int i = 0; i < 3; ++i) {
    const auto tab = static_cast<Code>(i);
    const auto w = std::min(std::max(63.0f, width(names[i], 13, true, false) + 17), tab_limit);
    button(
        {x, r.y + 5, w, 26}, names[i], [this, tab] { s_.code = tab; },
        s_.code == tab ? raised : pane, s_.code == tab ? cyan : dim, 0, 13, "Code tab " + names[i]);
    x += w + 4;
  }
  const auto error = !project_.active().error.empty();
  if (show_sync)
    label(error ? "⚠ XML 待闭合" : "✓ 双向实时同步", {r.right() - 202, r.y + 5, 114, 26}, 13,
          error ? amber : mint);
  button(
      {r.right() - 85, r.y + 5, 23, 22}, "", [this] { s_.dock = Dock::Bottom; },
      s_.dock == Dock::Bottom ? raised : pane, cyan, 0, 10, "Dock code below", "split");
  button(
      {r.right() - 57, r.y + 5, 23, 22}, "", [this] { s_.dock = Dock::Right; },
      s_.dock == Dock::Right ? raised : pane, dim, 0, 10, "Dock code right", "side");
  button(
      {r.right() - 29, r.y + 5, 23, 22}, "", [this] { s_.dock = Dock::Hidden; }, pane, dim, 0, 10,
      "Close code", "close");
  const float err_h = error ? 26 : 0;
  field(CodePane, {r.x + 1, r.y + header_height, r.w - 2, r.h - header_height - err_h}, "", false);
  if (error) {
    shape({r.x, r.bottom() - err_h, r.w, err_h}, rgb(0x453821));
    label(project_.active().error, {r.x + 10, r.bottom() - err_h, r.w - 20, err_h}, 13, amber);
  }
}

void Workbench::status(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  circle(16, r.y + r.h / 2, 3.5f, project_.active().error.empty() ? mint : amber);
  button({26, r.y + 2, 102, 21}, s_.tray ? "Hide services" : "Services",
         [this] { s_.tray = !s_.tray; }, pane, dim, 0, 11, "Toggle services", "database");
  button({132, r.y + 2, 84, 21}, "Source", [this] {
    s_.dock = s_.dock == Dock::Hidden ? Dock::Bottom : Dock::Hidden;
  }, pane, dim, 0, 11, "Toggle XML drawer", "code");
  text(s_.notice, {228, r.y, r.w - 497, r.h}, 12, dim);
  label(s_.selection.id, {r.right() - 257, r.y, 136, r.h}, 11, light);
  button({r.right() - 114, r.y + 2, 108, 21}, "Save  Ctrl+S",
         [this] { if (controls_.save) controls_.save(); }, raised, light, 0, 11, "Save project");
}

void Workbench::field_submit(Field id) {
  bool sync_fields = false;
  switch (id) {
  case QuickSearch: {
    const auto list = palette_matches(controls_.read(QuickSearch));
    if (!list.empty())
      apply_item(*list.front(), s_.selection);
    break;
  }
  case WidgetX:
  case WidgetY:
  case WidgetWidth:
  case WidgetHeight: {
    if (!widget_size_target_) break;
    const auto value = trim(controls_.read(id));
    int pixels = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, pixels);
    if (id == WidgetX || id == WidgetY) {
      const auto &target = *widget_size_target_;
      const auto zoom = s_.zoom / 100.f;
      const auto left = shell_area_.x + zoom;
      const auto top = frame_titlebar_.bottom();
      const auto length = id == WidgetX ? shell_area_.w - 2 * zoom - target.area.w
                                        : shell_area_.h - 34 * zoom - target.area.h;
      const auto max_value = std::max(0L, std::lround(length / target.scale));
      if (parsed.ec != std::errc{} || parsed.ptr != end || pixels < 0 || pixels > max_value) {
        s_.notice = "Enter a position between 0 and " + std::to_string(max_value) + " pixels";
        break;
      }
      auto offset = widget_offset(project_.selected());
      const auto current = id == WidgetX ? target.area.x - left : target.area.y - top;
      (id == WidgetX ? offset.x : offset.y) += pixels - std::lround(current / target.scale);
      sync_fields = project_.position_widget(target.selection, offset);
      controls_.write(id, "");
      break;
    }
    if (parsed.ec != std::errc{} || parsed.ptr != end || pixels < 1 || pixels > 3000) {
      s_.notice = "Enter a size between 1 and 3000 pixels";
      break;
    }
    WidgetResize resize{*widget_size_target_, project_.revision, {}, {}};
    (id == WidgetWidth ? resize.width : resize.height) = pixels;
    sync_fields = project_.resize_widget(resize.target.selection, resize.width, resize.height,
                                         resize.fixes_main_axis());
    controls_.write(id, "");
    break;
  }
  case Rename:
    sync_fields = project_.rename(controls_.read(Rename));
    break;
  case Classes:
    sync_fields = project_.set_classes(controls_.read(Classes));
    break;
  case PropertyName:
  case PropertyValue:
    sync_fields = project_.property(controls_.read(PropertyName), controls_.read(PropertyValue));
    break;
  case BindName:
  case BindValue:
    sync_fields = project_.binding(controls_.read(BindName), controls_.read(BindValue));
    break;
  case SignalName:
  case Receiver:
  case Slot:
    project_.connect(controls_.read(SignalName), controls_.read(Receiver), controls_.read(Slot));
    controls_.write(Slot, "");
    break;
  case InlineText:
    if (!inline_.id.empty()) {
      project_.select(inline_.doc, inline_.id);
      sync_fields = project_.property(inline_key_, controls_.read(InlineText));
      inline_ = {{}, {}};
    }
    break;
  default:
    break;
  }
  if (sync_fields)
    synchronize_selection();
}

void Workbench::field_changed(Field field, const std::string &value) {
  switch (field) {
  case CodePane:
    if (s_.code == Code::Xml) {
      if (project_.edit_source(value)) synchronize_selection();
    } else if (s_.code == Code::Controller)
      project_.edit_controller(value);
    break;
  case TreeSearch:
    outline_.offset = 0;
    break;
  case PaletteSearch:
    gallery_.offset = 0;
    break;
  case PropertyName:
    controls_.write(PropertyValue, prop(project_.selected(), value));
    break;
  case BindName:
    controls_.write(BindValue, binding_value(project_.selected(), value));
    break;
  default:
    break;
  }
}

bool Workbench::event(const gUIkits::Event &e) {
  using gUIkits::EventType;
  using gUIkits::KeyCode;
  using gUIkits::KeyMod;
  using gUIkits::MouseButton;
  const bool dialog = s_.quick || s_.font_settings_open;
  const bool ctrl = (e.mods & static_cast<int>(KeyMod::Control)) != 0;
  const bool over_canvas = stage_scroll_.rect.inside(e.x, e.y);
  if (e.type == EventType::KeyDown) {
    if (frame_drag_ || frame_resize_ || widget_resize_) {
      if (e.key == KeyCode::Escape) {
        frame_drag_.reset();
        frame_resize_.reset();
        widget_resize_.reset();
        pressed_ = false;
      }
      return true;
    }
    if (widget_drag_ && widget_drag_->started) {
      if (e.key == KeyCode::Escape) {
        widget_drag_.reset();
        pressed_ = false;
        pressed_name_.clear();
      }
      return true;
    }
    if (e.key == KeyCode::F9 && !s_.font_settings_open) {
      live();
      return true;
    }
    if (e.key == KeyCode::Escape) {
      if (s_.font_settings_open)
        close_font_settings();
      else if (s_.quick)
        s_.quick = false;
      else if (!inline_.id.empty())
        inline_ = {{}, {}};
      else
        return false;
      return true;
    }
    if (!dialog) {
      const auto &canvas = stage_scroll_.rect;
      if (ctrl && canvas.h > 0) {
        if (e.key == KeyCode::Num0 || e.key == KeyCode::Keypad0) {
          reset_stage_zoom(100);
          return true;
        }
        const bool zoom_in = e.key == KeyCode::Equal || e.key == KeyCode::KeypadAdd;
        const bool zoom_out = e.key == KeyCode::Minus || e.key == KeyCode::KeypadSubtract;
        if (zoom_in || zoom_out) {
          zoom_stage(s_.zoom + (zoom_in ? zoom_step : -zoom_step),
                     canvas.x + canvas.w / 2, canvas.y + canvas.h / 2);
          return true;
        }
      }
      if (e.key == KeyCode::P && !ctrl) {
        toggle_palette();
        return true;
      }
      if (e.key == KeyCode::Slash && !ctrl) {
        quick_insert();
        return true;
      }
      if (ctrl && e.key == KeyCode::GraveAccent) {
        s_.dock = s_.dock == Dock::Hidden ? Dock::Bottom : Dock::Hidden;
        return true;
      }
      if (!s_.live && (e.key == KeyCode::Delete || (ctrl && e.key == KeyCode::D))) {
        if (e.key == KeyCode::Delete)
          project_.remove();
        else
          project_.duplicate();
        synchronize_selection();
        return true;
      }
      if (ctrl && (e.key == KeyCode::Z || e.key == KeyCode::Y)) {
        if (project_.restore(e.key == KeyCode::Z))
          synchronize_selection();
        return true;
      }
    }
    const auto it =
        std::find_if(hits_.begin(), hits_.end(), [&](const Hit &h) { return h.name == focus_; });
    if ((e.key == KeyCode::Enter || e.key == KeyCode::Space) && it != hits_.end()) {
      auto run = it->run;
      run();
      return true;
    }
    if (e.key == KeyCode::Tab && !hits_.empty()) {
      const bool backwards = (e.mods & static_cast<int>(gUIkits::KeyMod::Shift)) != 0;
      const int count = static_cast<int>(hits_.size());
      const int index =
          it == hits_.end() ? (backwards ? count : -1) : static_cast<int>(it - hits_.begin());
      const int next = index + (backwards ? -1 : 1);
      if (next < 0 || next >= count) {
        if (!dialog) {
          focus_.clear();
          return false;
        }
        focus_ = hits_[backwards ? count - 1 : 0].name;
      } else
        focus_ = hits_[next].name;
      return true;
    }
    return false;
  }
  if (e.type == EventType::FocusOut) {
    const bool active = panning_stage_ || pressed_ || drag_item_;
    panning_stage_ = false;
    pressed_ = false;
    drag_item_ = mouse_item_ = nullptr;
    widget_drag_.reset();
    frame_drag_.reset();
    frame_resize_.reset();
    widget_resize_.reset();
    pressed_name_.clear();
    focus_.clear();
    return active;
  }
  if (e.type == EventType::MouseLeave && !pressed_ && !panning_stage_) {
    mouse_x_ = mouse_y_ = -1;
    return true;
  }
  if (e.type == EventType::MouseWheel) {
    if (dialog || frame_drag_ || frame_resize_ || widget_resize_)
      return true;
    for (auto *scroll : {&gallery_, &inspector_, &outline_}) {
      if (scroll->rect.inside(e.x, e.y)) {
        scroll->offset = std::clamp(scroll->offset - e.delta_y * 51, 0.0f, scroll->limit);
        return true;
      }
    }
    if (over_canvas) {
      const bool shift = (e.mods & static_cast<int>(KeyMod::Shift)) != 0;
      if (ctrl) {
        const int delta = static_cast<int>(std::lround(std::clamp(e.delta_y, -4.0f, 4.0f) *
                                                       zoom_step));
        zoom_stage(s_.zoom + delta, e.x, e.y);
      } else if (shift) {
        pan_stage(-(e.delta_x + e.delta_y) * 51, 0);
      } else {
        pan_stage(-e.delta_x * 51, -e.delta_y * 51);
      }
      return true;
    }
    return false;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Middle && !dialog && !pressed_ &&
      over_canvas) {
    panning_stage_ = true;
    last_stage_.clear();
    mouse_x_ = e.x;
    mouse_y_ = e.y;
    return true;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    if (panning_stage_ || frame_resize_ || widget_resize_)
      return true;
    pressed_ = true;
    press_x_ = e.x;
    press_y_ = e.y;
    drag_item_ = mouse_item_ = nullptr;
    widget_drag_.reset();
    frame_drag_.reset();
    pressed_name_.clear();
    const bool on_design = over_canvas && !dialog && !s_.live && !gallery_.rect.inside(e.x, e.y);
    if (on_design && widget_size_target_ && widget_size_grip_.inside(e.x, e.y)) {
      widget_resize_ = WidgetResize{*widget_size_target_, project_.revision, {}, {}};
      last_stage_.clear();
      return true;
    }
    if (on_design && !stage_frame_doc_.empty()) {
      const bool corner = frame_corner_grip_.inside(e.x, e.y);
      const bool horizontal = corner || frame_right_grip_.inside(e.x, e.y);
      const bool vertical = corner || frame_bottom_grip_.inside(e.x, e.y);
      if (horizontal || vertical) {
        const float zoom = s_.zoom / 100.0f;
        frame_resize_ = FrameResize{stage_frame_doc_, shell_area_,
                                    {shell_area_.w / zoom, shell_area_.h / zoom}, horizontal, vertical};
        last_stage_.clear();
        return true;
      }
    }
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
      if (!it->area.inside(e.x, e.y))
        continue;
      pressed_name_ = it->name;
      mouse_item_ = it->drag;
      if (it->widget && on_design)
        widget_drag_ = WidgetDrag{*it->widget};
      break;
    }
    if (pressed_name_.empty() && on_design && frame_titlebar_.inside(e.x, e.y)) {
      frame_drag_ = FrameDrag{frame_titlebar_, {}};
      last_stage_.clear();
    }
    return true;
  }
  if (e.type == EventType::MouseMove) {
    if (panning_stage_)
      pan_stage(mouse_x_ - e.x, mouse_y_ - e.y);
    mouse_x_ = e.x;
    mouse_y_ = e.y;
    if (frame_drag_) {
      drag_frame(e.x, e.y);
      return true;
    }
    if (frame_resize_ || widget_resize_) {
      update_resize(e.x, e.y);
      return true;
    }
    if (pressed_ && (mouse_item_ || widget_drag_) &&
        std::hypot(e.x - press_x_, e.y - press_y_) >= 7) {
      drag_item_ = mouse_item_;
      if (widget_drag_ && !widget_drag_->started) {
        widget_drag_->started = true;
        last_stage_.clear();
      }
    }
    return true;
  }
  if (e.type == EventType::MouseUp && panning_stage_) {
    panning_stage_ = false;
    return true;
  }
  if (e.type != EventType::MouseUp || e.button != MouseButton::Left || !pressed_)
    return false;
  pressed_ = false;
  if (frame_drag_) {
    finish_frame_drag(e.x, e.y);
    return true;
  }
  if (frame_resize_ || widget_resize_) {
    finish_resize(e.x, e.y);
    return true;
  }
  if (widget_drag_) {
    const auto drag = *widget_drag_;
    const auto placement = drag.started ? widget_placement(e.x, e.y) : std::nullopt;
    widget_drag_.reset();
    if (drag.started) {
      if (placement) {
        const bool changed = placement->offset
            ? project_.position_widget(drag.source, *placement->offset)
            : project_.move_widget(drag.source, placement->target.selection, placement->drop);
        if (changed) synchronize_selection();
      }
      pressed_name_.clear();
      return true;
    }
  }
  if (drag_item_) {
    for (auto it = drop_targets_.rbegin(); it != drop_targets_.rend(); ++it) {
      if (!it->area.inside(e.x, e.y) || !it->accepts_children)
        continue;
      apply_item(*drag_item_, it->selection);
      break;
    }
    drag_item_ = mouse_item_ = nullptr;
    return true;
  }
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (!it->area.inside(e.x, e.y) || it->name != pressed_name_)
      continue;
    focus_ = it->name;
    auto run = it->run;
    run();
    return true;
  }
  return false;
}

} // namespace toadstudio
