#include "workbench.h"

#include <flexUI/text_util.h>

#include <algorithm>
#include <cmath>
#include <sstream>

namespace toadstudio {
namespace {

const char *mode_names[] = {"Design 设计", "Split 分屏", "XML 源码"};
const char *variants[] = {"", "hover", "dark"};

Rect intersect(Rect a, Rect b) {
  const auto x = std::max(a.x, b.x), y = std::max(a.y, b.y);
  return {x, y, std::max(0.0f, std::min(a.right(), b.right()) - x),
          std::max(0.0f, std::min(a.bottom(), b.bottom()) - y)};
}

const char *font_for(std::uint32_t cp, bool mono) {
  if (cp >= 0x3000 && cp <= 0xffef)
    return "studio-cjk";
  if (cp >= 0x1f300)
    return flexUI::get_emoji_font_name();
  return mono ? "studio-mono" : "sans-serif";
}

struct FontRun {
  std::string text;
  const char *font;
};

std::vector<FontRun> runs(const std::string &value, bool mono) {
  std::vector<FontRun> result;
  for (const auto &segment : flexUI::segment_text(value)) {
    if (segment.type == flexUI::TextSegmentType::Emoji) {
      result.push_back({segment.text, flexUI::get_emoji_font_name()});
      continue;
    }
    const auto &text = segment.text;
    for (std::size_t cursor = 0; cursor < text.size();) {
      const auto cp = flexUI::utf8_next_scalar(text, cursor);
      const auto *font = font_for(cp.value, mono);
      if (result.empty() || std::string_view(result.back().font) != font)
        result.push_back({{}, font});
      result.back().text.append(text, cp.byte_offset, cp.byte_length);
    }
  }
  return result;
}

constexpr std::pair<std::string_view, std::string_view> icons[] = {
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
                  flexUI::Paint::solid(fill),
                  stroke > 0 ? flexUI::Paint::solid(outline) : flexUI::Paint::none(), stroke);
}

void Workbench::line(float x1, float y1, float x2, float y2, Color ink, float w) {
  out_->draw_line(x1, y1, x2, y2, flexUI::Paint::solid(ink), w);
}

void Workbench::circle(float x, float y, float radius, unsigned ink) {
  if (radius > 0)
    out_->draw_circle(x, y, radius, flexUI::Paint::solid(rgb(ink)), flexUI::Paint::none(), 0);
}

void Workbench::icon(std::string_view name, Rect box, unsigned ink) {
  const auto it = std::find_if(std::begin(icons), std::end(icons),
                               [&](const auto &item) { return item.first == name; });
  if (it == std::end(icons))
    return;
  out_->save();
  out_->translate(box.x, box.y);
  out_->scale(box.w / 24, box.h / 24);
  out_->stroke_path(std::string(it->second), flexUI::Paint::solid(rgb(ink)), 1.8f);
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
      flexUI::utf8_next_scalar(line, pos);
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
        rgb(0x506784), 2);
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
  controls_.write(Classes, item.attribute("tw").value());
  std::string key = "text";
  if (const auto first = item.child("property"))
    key = first.attribute("name").value();
  else if (std::string_view(item.name()) == "object")
    key = "baseUrl";
  controls_.write(PropertyName, key);
  controls_.write(PropertyValue, prop(item, key));
  controls_.write(BindName, key);
  controls_.write(BindValue, binding_value(item, key));
  controls_.write(SignalName, "onClick");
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
  if (s_.palette)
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
    s_.quick = false;
    if (!s_.pinned)
      s_.palette = false;
    synchronize_selection();
  }
}

std::vector<const Json *> Workbench::palette_matches(const std::string &query) const {
  std::vector<const Json *> matches;
  for (const auto &group : project_.palette)
    for (const auto &item : group.at("items"))
      if (contains(item.value("label", "") + " " + item.value("desc", ""), query))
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

void Workbench::paint(float width, float height, flexUI::RenderCommandList &out) {
  out_ = &out;
  hits_.clear();
  stage_targets_.clear();
  drop_targets_.clear();
  fields_.fill({});
  outline_.rect = gallery_.rect = inspector_.rect = stage_scroll_.rect = resize_handle_ = {};
  shell_area_ = frame_titlebar_ = {};
  stage_frame_doc_.clear();
  window_ = {0, 0, width, height};
  clip_ = window_;
  shape(window_, rgb(bg));
  const Rect area{0, 44, width, std::max(0.0f, height - 71)};
  const float rail = 43;
  const float left = s_.tree && !s_.zen ? std::min(289.0f, width * .22f) : 0;
  const float pin = s_.palette && s_.pinned && !s_.zen ? std::min(247.0f, width * .2f) : 0;
  const float right = s_.inspector && !s_.zen ? std::min(320.0f, width * .28f) : 0;
  center_ = {rail + left + pin, 44, std::max(10.0f, width - rail - left - pin - right), area.h};
  if (left > 0)
    outline({rail, area.y, left, area.h});
  if (pin > 0)
    palette({rail + left, area.y, pin, area.h});
  if (right > 0)
    sidebar({width - right, area.y, right, area.h});
  clip(center_, [&] {
    const bool drawer = s_.dock != Dock::Hidden;
    const float drawer_height = 86.0f + 8 * s_.fonts.editor_line_height();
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
  activity({0, area.y, rail, area.h});
  header({0, 0, width, 44});
  status({0, height - 27, width, 27});
  if (s_.palette && !s_.pinned && !s_.zen)
    palette({rail, area.y, std::min(290.0f, width - rail), area.h});
  if (s_.font_settings_open)
    font_settings();
  else if (s_.quick)
    quick_dialog();
  if (drag_item_) {
    shape({mouse_x_ + 10, mouse_y_ + 8, 153, 23}, rgb(0x113149), 5, rgb(cyan), 1);
    text(drag_item_->value("label", ""), {mouse_x_ + 15, mouse_y_ + 8, 143, 23}, 10, cyan);
  }
  if (widget_drag_ && widget_drag_->started)
    draw_widget_drag();
  out_ = nullptr;
}

void Workbench::header(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  shape({12, 9, 24, 24}, rgb(0x1476c0), 7);
  icon("layers", {17, 14, 14, 14}, white);
  const float brand_width = std::max(84.0f, width("ToadStudio", 15, true, false));
  text("ToadStudio", {44, 0, brand_width, 44}, 15, white, true);
  float left_end = 198;
  if (r.w > 870) {
    const float tag_x = 45 + brand_width;
    const float tag_width = 10 + width("WYSIWYG + XML", 10, false, true);
    const bool show_tag = r.w >= 1240 || s_.fonts.ui <= FontSettings::default_ui;
    if (show_tag) {
      shape({tag_x, 12, tag_width, 20}, rgb(0x10364b), 3, rgb(0x17647b), 1);
      label("WYSIWYG + XML", {tag_x + 5, 12, tag_width - 9, 20}, 10, cyan);
    }
    const float palette_x = show_tag ? std::max(220.0f, tag_x + tag_width + 9) : tag_x + 9;
    const float palette_width = std::max(92.0f, 28 + width("组件库 (P)", 12, true, false));
    const float quick_x = palette_x + palette_width + 11;
    const float quick_width = std::max(109.0f, 10 + width("速插控件 (/)", 13, true, false));
    button(
        {palette_x, 8, palette_width, 28}, "组件库 (P)", [this] { toggle_palette(); },
        s_.palette ? 0x10384e : bg, light, border, 12, "Component palette", "plus");
    button(
        {quick_x, 8, quick_width, 28}, "速插控件 (/)", [this] { quick_insert(); }, bg, light, border, 13,
        "Quick insert");
    left_end = quick_x + quick_width;
  } else {
    const float compact_x = 49 + brand_width;
    button(
        {compact_x, 8, 32, 28}, "", [this] { toggle_palette(); }, bg, cyan, border, 11,
        "Component palette", "plus");
    button(
        {compact_x + 39, 8, 31, 28}, "/", [this] { quick_insert(); }, bg, light, border, 11,
        "Quick insert");
    left_end = compact_x + 70;
  }
  const bool short_labels = r.w < 980;
  const float button_w = short_labels ? 36.0f : 71.0f;
  const float run_x = r.right() - (short_labels ? 126 : 220);
  const Rect font_button{run_x - (short_labels ? 47 : 68), 7, short_labels ? 40.0f : 60.0f, 29};
  const bool mode_icons = r.w >= 1240;
  const float mode_width = font_button.x - left_end - 16;
  const bool short_modes = mode_width < 255;
  const char *captions[] = {short_modes ? "设计" : mode_names[0],
                            short_modes ? "分屏" : mode_names[1],
                            short_modes ? "源码" : mode_names[2]};
  float control_w = mode_icons ? 103.0f : short_modes ? 61.0f : 87.0f;
  for (const auto *caption : captions)
    control_w = std::max(control_w, width(caption, 12, true, false) + (mode_icons ? 30 : 12));
  const float top_x = std::max(left_end + 8,
                               std::min(r.w / 2 - 112, font_button.x - 3 * control_w - 8));
  const Dock docks[] = {Dock::Hidden, Dock::Bottom, Dock::Full};
  const char *glyphs[] = {"eye", "split", "code"};
  const auto selected = s_.dock == Dock::Hidden ? 0 : s_.dock == Dock::Full ? 2 : 1;
  shape({top_x - 2, 6, 3 * control_w + 4, 32}, rgb(bg), 7, rgb(border), 1);
  for (int i = 0; i < 3; ++i) {
    button(
        {top_x + i * control_w, 8, control_w - 2, 27}, captions[i],
        [this, dock = docks[i]] { s_.dock = dock; }, i == selected ? indigo : bg,
        i == selected ? white : dim, 0, 12, mode_names[i], mode_icons ? glyphs[i] : "");
  }
  button(
      font_button, short_labels ? "Aa" : "字体",
      [this] {
        s_.font_settings_open = true;
        focus_ = "Decrease interface font size";
      },
      bg, light, border, 13, "Font settings");
  button(
      {run_x, 7, button_w, 29}, short_labels ? "" : "设计",
      [this] {
        if (s_.live)
          live();
      },
      s_.live ? bg : 0x0b3549, cyan, border, 13, "Design mode", "cursor");
  button(
      {run_x + button_w + 5, 7, short_labels ? 46.0f : 98.0f, 29},
      short_labels ? "F9" : "运行 F9",
      [this] {
        if (!s_.live)
          live();
      },
      s_.live ? 0x087d62 : bg, s_.live ? white : light, border, 12, "Run preview",
      short_labels ? "" : "play");
  button(
      {r.right() - 41, 7, 29, 29}, "",
      [this] {
        s_.inspector = !s_.inspector;
        s_.zen = false;
      },
      raised, cyan, border, 10, "Toggle Inspector", "side");
}

void Workbench::activity(Rect r) {
  shape(r, rgb(bg), 0, rgb(border), 1);
  button(
      {5, r.y + 9, 33, 34}, "", [this] { toggle_palette(); }, s_.palette ? 0x0c3445 : bg, dim, 0,
      10, "Palette activity", "plus");
  button(
      {5, r.y + 49, 33, 34}, "",
      [this] {
        s_.tree = !s_.tree;
        s_.zen = false;
      },
      s_.tree ? 0x2b2851 : bg, s_.tree ? 0xa5a9fc : dim, border, 10, "Toggle project tree", "tree");
  button(
      {5, r.y + 89, 33, 34}, "",
      [this] { s_.dock = s_.dock == Dock::Hidden ? Dock::Bottom : Dock::Hidden; },
      s_.dock == Dock::Hidden ? bg : 0x083735, mint, border, 10, "Toggle code drawer", "code");
  button(
      {5, r.bottom() - 39, 33, 34}, "", [this] { s_.zen = !s_.zen; }, bg, s_.zen ? cyan : dim, 0,
      10, "Zen mode", "expand");
}

void Workbench::tree_rows(std::vector<TreeRow> &rows, const std::string &doc, Xml node, int depth,
                          std::string path) {
  const std::string tag = node.name();
  const std::string id = node.attribute("id").value();
  if (tag == "widget" || tag == "object" || tag == "action") {
    const auto type = node.attribute("class").as_string("Action");
    path = "node:" + doc + ":" + id;
    const bool viewport = std::string_view(type) == "Viewport";
    const bool has = static_cast<bool>(node.child("widget")) || viewport;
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
        name == "widget")
      tree_rows(rows, doc, child, depth, path);
  }
}

void Workbench::outline(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  shape({r.x, r.y, r.w, 37}, rgb(0x0d1527));
  icon("tree", {r.x + 11, r.y + 10, 15, 15}, 0xaaa4ff);
  text("工程与组件大纲树", {r.x + 32, r.y, r.w - 68, 36}, 15, white, true);
  button(
      {r.right() - 32, r.y + 7, 22, 23}, "", [this] { s_.tree = false; }, 0, dim, 0, 10,
      "Hide project tree", "close");
  field(TreeSearch, {r.x + 9, r.y + 46, r.w - 18, 27}, "过滤窗体 / #id / Action…");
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
      const auto fill = selected ? 0x262750 : cell.inside(mouse_x_, mouse_y_) ? raised : 0;
      if (fill)
        shape(cell, rgb(fill), 5, rgb(0x4e459a), selected ? 1 : 0);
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
  const Rect top{r.x + 11, r.y + 10, r.w - 22, 60};
  const auto item = project_.selected();
  if (item) {
    const std::string role = item.attribute("class").as_string("Action");
    shape({top.x, top.y, std::min(111.0f, width(role, 13, false, true) + 27), 22}, rgb(0x23254f), 4,
          rgb(0x474487), 1);
    label("<" + role + ">", {top.x + 5, top.y, 105, 22}, 13, 0xc4c1ff);
    label(s_.selection.doc, {top.right() - 148, top.y, 148, 22}, 12, dim);
    text("#", {top.x, top.y + 29, 13, 25}, 13, dim);
    field(Rename, {top.x + 16, top.y + 29, top.w - 69, 25}, "组件 ID");
    button(
        {top.right() - 46, top.y + 29, 46, 25}, "改名", [this] { field_submit(Rename); }, raised,
        cyan);
  } else
    label("选择组件以检查属性", top);
  const auto *styles = width("Tailwind 样式", 13, true, false) <= r.w / 3 - 8
                           ? "Tailwind 样式" : "样式";
  const char *tabs[] = {styles, "属性 & 绑定", "信号槽连接"};
  for (int i = 0; i < 3; ++i) {
    const Rect b{r.x + i * r.w / 3, r.y + 76, r.w / 3, 34};
    const auto tab = static_cast<Tab>(i);
    button(
        b, tabs[i], [this, tab] { choose_tab(tab); }, s_.tab == tab ? pane : bg,
        s_.tab == tab ? white : dim, 0, 13);
    if (s_.tab == tab)
      shape({b.x, b.bottom() - 2, b.w, 2}, rgb(cyan));
  }
  inspector_.rect = {r.x + 10, r.y + 119, r.w - 20, r.h - 128};
  inspector_.limit = std::max(0.0f, 640 - inspector_.rect.h);
  inspector_.offset = std::clamp(inspector_.offset, 0.0f, inspector_.limit);
  clip(inspector_.rect, [&] {
    const Rect body{inspector_.rect.x, inspector_.rect.y - inspector_.offset, inspector_.rect.w,
                    645};
    if (!item)
      label("未选中节点", {body.x + 8, body.y + 17, body.w - 16, 28});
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
  if (std::string_view(project_.selected().name()) != "widget") {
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
  const auto value = std::string(item.attribute("tw").value());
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
  shape({r.x, r.y, r.w, 133}, rgb(bg), 9, rgb(border), 1);
  text("属性值 (Properties)", {r.x + 11, r.y + 8, r.w - 22, 22}, 14, white, true);
  float y = r.y + 33;
  for (auto child : item.children("property")) {
    if (y > r.y + 84)
      break;
    const auto key = std::string(child.attribute("name").value());
    const auto value = std::string(child.attribute("value").value());
    label(key, {r.x + 12, y, 91, 23}, 13, cyan);
    text(value, {r.x + 111, y, r.w - 121, 23}, 14, light);
    hit({r.x + 8, y, r.w - 16, 23}, "Edit property " + key, [this, key, value] {
      controls_.write(PropertyName, key);
      controls_.write(PropertyValue, value);
      controls_.focus(PropertyValue);
    });
    y += 24;
  }
  if (y == r.y + 33)
    label("编辑属性或添加新属性", {r.x + 12, y, r.w - 24, 22}, 10);
  field(PropertyName, {r.x + 9, r.y + 103, 86, 24}, "属性名称");
  field(PropertyValue, {r.x + 100, r.y + 103, r.w - 157, 24}, "属性值");
  button(
      {r.right() - 53, r.y + 103, 44, 24}, "应用", [this] { field_submit(PropertyValue); },
      0x144358, cyan, border, 10);
  shape({r.x, r.y + 147, r.w, 172}, rgb(bg), 9, rgb(border), 1);
  text("绑定表达式 (Bindings)", {r.x + 11, r.y + 154, r.w - 22, 24}, 14, mint, true);
  y = r.y + 183;
  for (auto child : item.children("bind")) {
    if (y > r.y + 224)
      break;
    const auto key = std::string(child.attribute("property").value());
    const auto value = std::string(child.attribute("expr").value());
    label(key, {r.x + 12, y, 76, 22}, 10, mint);
    label(value, {r.x + 92, y, r.w - 101, 22}, 10, light);
    hit({r.x + 8, y, r.w - 16, 22}, "Edit binding " + key, [this, key, value] {
      controls_.write(BindName, key);
      controls_.write(BindValue, value);
      controls_.focus(BindValue);
    });
    y += 23;
  }
  if (y == r.y + 183)
    label("可将属性绑定到数据源", {r.x + 12, y, r.w - 24, 22});
  field(BindName, {r.x + 9, r.y + 254, r.w - 18, 24}, "绑定属性");
  field(BindValue, {r.x + 9, r.y + 285, r.w - 76, 24}, "表达式");
  button(
      {r.right() - 61, r.y + 285, 52, 24}, "绑定", [this] { field_submit(BindValue); }, 0x10463e,
      mint, border, 10);
  const auto link = item.attribute("action");
  const auto modal = item.attribute("modal");
  if (link || modal) {
    shape({r.x, r.y + 336, r.w, 37}, rgb(0x24254c), 8, rgb(border), 1);
    label(link ? "Action → " + std::string(link.value()) : "Modal → " + std::string(modal.value()),
          {r.x + 9, r.y + 336, r.w - 18, 37}, 10, 0xc4b5fd);
  }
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
  clip(r, [&] {
    // The drawer covers stage and tree hit targets while it is open.
    hit(r, "Component drawer", [] {});
    shape(r, rgb(0x111a2e), 0, rgb(border), 1);
    text("组件库", {r.x + 15, r.y + 5, r.w - 108, 27}, 16, white, true);
    label("拖曳到容器或点击插入", {r.x + 15, r.y + 30, r.w - 30, 20});
    button(
        {r.right() - 83, r.y + 9, 23, 24}, s_.compact_palette ? "▤" : "◫",
        [this] {
          s_.compact_palette = !s_.compact_palette;
          gallery_.offset = 0;
        },
        raised, dim, border, 11, "Toggle compact component palette");
    button(
        {r.right() - 56, r.y + 9, 23, 24}, "", [this] { s_.pinned = !s_.pinned; }, raised,
        s_.pinned ? cyan : dim, border, 11, "Pin component drawer", "pin");
    button(
        {r.right() - 29, r.y + 9, 23, 24}, "", [this] { s_.palette = false; }, raised, dim, border,
        11, "Close component drawer", "close");
    field(PaletteSearch, {r.x + 11, r.y + 54, r.w - 22, 27}, "搜索控件 (Table, Card, Timer)...");
    const auto query = controls_.read(PaletteSearch);
    const float step = s_.compact_palette ? 35 : 61;
    gallery_.rect = {r.x + 10, r.y + 88, r.w - 19, r.h - 94};
    float content = 8;
    for (const auto &group : project_.palette) {
      content += 28;
      if (collapsed_.count(group.value("id", "")) && query.empty())
        continue;
      for (const auto &item : group.at("items"))
        if (contains(press_label(item) + " " + item.value("desc", ""), query))
          content += step;
    }
    gallery_.limit = std::max(0.0f, content - gallery_.rect.h);
    gallery_.offset = std::clamp(gallery_.offset, 0.0f, gallery_.limit);
    clip(gallery_.rect, [&] {
      float y = gallery_.rect.y - gallery_.offset;
      for (const auto &group : project_.palette) {
        const auto id = group.value("id", "");
        const auto is_open = !collapsed_.count(id) || !query.empty();
        const Rect category{gallery_.rect.x, y, gallery_.rect.w - 6, 25};
        button(
            category, std::string(is_open ? "⌄ " : "› ") + group.value("title", ""),
            [this, id] {
              if (!collapsed_.erase(id))
                collapsed_.insert(id);
            },
            pane, light, border, 13, "Category " + id);
        y += 28;
        if (!is_open)
          continue;
        for (const auto &item : group.at("items")) {
          const auto item_label = press_label(item);
          if (!contains(item_label + " " + item.value("desc", ""), query))
            continue;
          const Rect card{gallery_.rect.x, y, gallery_.rect.w - 6, step - 5};
          y += step;
          if (intersect(card, gallery_.rect).h <= 0)
            continue;
          const auto accent = item.value("isNonVisual", false) ? amber : cyan;
          shape(card, rgb(card.inside(mouse_x_, mouse_y_) ? raised : bg), 7, rgb(border), 1);
          const float icon_w = s_.compact_palette ? 24 : 43;
          shape({card.x + 7, card.y + 6, icon_w, card.h - 12}, rgb(0x19324a), 4);
          const auto cls = item.value("className", "");
          const auto symbol = item.value("isNonVisual", false) ? (cls == "Timer" ? "clock" : "zap")
                              : cls == "DataTable"             ? "database"
                              : cls == "Panel"                 ? "side"
                                                               : "window";
          const float glyph = s_.compact_palette ? 13 : 19;
          icon(symbol,
               {card.x + 7 + (icon_w - glyph) / 2, card.y + (card.h - glyph) / 2, glyph, glyph},
               accent);
          const auto x = card.x + icon_w + 15;
          text(item_label,
               {x, card.y + (s_.compact_palette ? 0 : 5), card.right() - x - 5,
                s_.compact_palette ? card.h : 23},
               14, light, true);
          if (!s_.compact_palette)
            text(item.value("desc", ""), {x, card.y + 28, card.right() - x - 6, 19}, 12, dim);
          hit(
              card, "Insert " + item.value("kind", ""),
              [this, item = &item] { apply_item(*item, s_.selection); }, &item);
        }
      }
    });
    scrollbar(gallery_);
  });
}

void Workbench::quick_dialog() {
  hits_.clear();
  for (int i = 0; i < FieldCount; ++i)
    if (i != QuickSearch)
      fields_[i] = {};
  shape(window_, rgb(0, .40f));
  const float w = std::min(480.0f, window_.w - 36);
  const Rect r{(window_.w - w) / 2, 90, w, 267};
  shape(r, rgb(pane), 13, rgb(0x39647c), 1);
  text("速插组件", {r.x + 14, r.y + 6, w - 60, 27}, 16, white, true);
  button(
      {r.right() - 36, r.y + 8, 26, 24}, "", [this] { s_.quick = false; }, raised, dim, border, 11,
      "Close quick insert", "close");
  field(QuickSearch, {r.x + 12, r.y + 38, w - 24, 28}, "输入组件名称后回车…");
  const auto list = palette_matches(controls_.read(QuickSearch));
  if (list.empty())
    label("没有匹配的组件", {r.x + 15, r.y + 78, r.w - 30, 30});
  for (int i = 0; i < std::min(6, static_cast<int>(list.size())); ++i) {
    button(
        {r.x + 12, r.y + 76 + i * 30, w - 24, 26}, press_label(*list[i]),
        [this, item = list[i]] { apply_item(*item, s_.selection); }, i == 0 ? 0x263154 : bg,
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
  resize_handle_ = {};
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
    out_->draw_text("<Button id=\"btnSync\">", sample.x + 12, top, "studio-code", size, false,
                    rgb(white));
    out_->draw_text("  <!-- 同步成员 -->", sample.x + 12, top + line, "studio-code", size, false,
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
  const float number_size = s_.fonts.editor - 3;
  const Rect gutter{r.x, r.y + header_height, std::max(44.0f, number_size * 2.7f + 10),
                    r.h - header_height - err_h};
  const Rect editor{gutter.right(), gutter.y, r.w - gutter.w - 4, std::max(1.0f, gutter.h)};
  shape(gutter, rgb(0x10192b), 0, rgb(border), 1);
  const auto source = code_text();
  const auto viewport = controls_.code_viewport();
  const int first = std::max(0, static_cast<int>(viewport.scroll / viewport.line_height));
  const int lines = 1 + static_cast<int>(std::count(source.begin(), source.end(), '\n'));
  const int last = std::min(lines, first + 2 + static_cast<int>(gutter.h / viewport.line_height));
  const auto id_at = s_.code == Code::Xml && !s_.selection.id.empty()
                         ? source.find("id=\"" + s_.selection.id + "\"")
                         : std::string::npos;
  const auto highlighted =
      id_at == std::string::npos
          ? -1
          : static_cast<int>(std::count(source.begin(), source.begin() + id_at, '\n'));
  clip(gutter, [&] {
    for (int i = first; i < last; ++i) {
      const auto y = editor.y + viewport.padding_top + i * viewport.line_height - viewport.scroll;
      if (i == highlighted)
        shape({gutter.x + 1, y, gutter.w - 2, viewport.line_height}, rgb(0x143a58), 3);
      const auto number = std::to_string(i + 1);
      const bool active = i == highlighted;
      const float number_width = controls_.measure(number, "studio-code", number_size, false);
      out_->draw_text(number, gutter.x + (gutter.w - number_width) / 2,
                      y + (viewport.line_height - number_size) / 2, "studio-code", number_size,
                      false, rgb(active ? cyan : dim));
    }
  });
  field(CodePane, editor, "", false);
  if (error) {
    shape({r.x, r.bottom() - err_h, r.w, err_h}, rgb(0x453821));
    label(project_.active().error, {r.x + 10, r.bottom() - err_h, r.w - 20, err_h}, 13, amber);
  }
}

void Workbench::status(Rect r) {
  shape(r, rgb(pane), 0, rgb(border), 1);
  circle(16, r.y + r.h / 2, 3.5f, project_.active().error.empty() ? mint : amber);
  const auto *drawer = s_.dock == Dock::Hidden ? "展开 XML 抽屉" : "收起 XML 抽屉";
  const float drawer_width = width(drawer, 12, true, false) + 16;
  const float drawer_x = r.right() - drawer_width - 8;
  const float save_width = 114;
  const float save_x = drawer_x - save_width - 8;
  const char *hint = "拖动控件 · Ctrl + 滚轮缩放 · 中键平移";
  const bool show_hint = r.w >= 1060 && stage_scroll_.rect.h > 0;
  const float hint_width = show_hint ? width(hint, 12, false, true) + 16 : 0;
  text(s_.notice, {27, r.y, save_x - hint_width - 41, r.h}, 13, light);
  if (show_hint)
    label(hint, {save_x - hint_width, r.y, hint_width - 8, r.h}, 12);
  button({save_x, r.y + 3, save_width, 21}, "保存 Ctrl+S",
         [this] { if (controls_.save) controls_.save(); }, raised, light, border, 12,
         "Save project");
  button(
      {drawer_x, r.y + 3, drawer_width, 21}, drawer,
      [this] { s_.dock = s_.dock == Dock::Hidden ? Dock::Bottom : Dock::Hidden; }, raised, cyan, 0,
      12, "Toggle XML drawer");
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
    if (s_.code == Code::Xml)
      project_.edit_source(value);
    else if (s_.code == Code::Controller)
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

bool Workbench::event(const flexUI::Event &e) {
  using flexUI::EventType;
  using flexUI::KeyCode;
  using flexUI::KeyMod;
  using flexUI::MouseButton;
  const bool dialog = s_.quick || s_.font_settings_open;
  const bool ctrl = (e.mods & static_cast<int>(KeyMod::Control)) != 0;
  const bool over_canvas = stage_scroll_.rect.inside(e.x, e.y);
  if (e.type == EventType::KeyDown) {
    if (frame_drag_) {
      if (e.key == KeyCode::Escape) {
        frame_drag_.reset();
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
      else if (s_.palette && !s_.pinned)
        s_.palette = false;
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
      const bool backwards = (e.mods & static_cast<int>(flexUI::KeyMod::Shift)) != 0;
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
    const bool active = panning_stage_ || pressed_ || resizing_ || drag_item_;
    panning_stage_ = false;
    pressed_ = resizing_ = false;
    drag_item_ = mouse_item_ = nullptr;
    widget_drag_.reset();
    frame_drag_.reset();
    pressed_name_.clear();
    focus_.clear();
    return active;
  }
  if (e.type == EventType::MouseLeave && !pressed_ && !panning_stage_) {
    mouse_x_ = mouse_y_ = -1;
    return true;
  }
  if (e.type == EventType::MouseWheel) {
    if (dialog || frame_drag_)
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
      over_canvas && (!s_.palette || s_.pinned || !gallery_.rect.inside(e.x, e.y))) {
    panning_stage_ = true;
    last_stage_.clear();
    mouse_x_ = e.x;
    mouse_y_ = e.y;
    return true;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    if (panning_stage_)
      return true;
    pressed_ = true;
    press_x_ = e.x;
    press_y_ = e.y;
    drag_item_ = mouse_item_ = nullptr;
    widget_drag_.reset();
    frame_drag_.reset();
    pressed_name_.clear();
    resizing_ = over_canvas && resize_handle_.inside(e.x, e.y);
    resize_width_ = s_.stage_width;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
      if (!it->area.inside(e.x, e.y))
        continue;
      pressed_name_ = it->name;
      mouse_item_ = it->drag;
      if (it->widget && !resizing_ && !dialog && !s_.live)
        widget_drag_ = WidgetDrag{*it->widget};
      break;
    }
    if (pressed_name_.empty() && over_canvas && !resizing_ && !dialog && !s_.live &&
        !gallery_.rect.inside(e.x, e.y) && frame_titlebar_.inside(e.x, e.y)) {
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
    if (pressed_ && resizing_)
      s_.stage_width =
          std::clamp(resize_width_ + (e.x - press_x_) * 100 / s_.zoom, 480.0f, 1080.0f);
    if (pressed_ && !resizing_ && (mouse_item_ || widget_drag_) &&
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
  if (widget_drag_) {
    const auto drag = *widget_drag_;
    const auto placement = drag.started ? widget_placement(e.x, e.y) : std::nullopt;
    widget_drag_.reset();
    if (drag.started) {
      if (placement && project_.move_widget(drag.source, placement->target.selection,
                                           placement->drop))
        synchronize_selection();
      pressed_name_.clear();
      return true;
    }
  }
  if (resizing_) {
    resizing_ = false;
    return true;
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
