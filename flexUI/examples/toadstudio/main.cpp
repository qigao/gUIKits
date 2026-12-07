#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
  #undef interface
#endif

#include "project.h"
#include "workbench.h"

#include <flexUI/element.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/native_canvas_widget.h>
#include <flexUI/text_layout.h>
#include <flexUI/text_util.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/textarea_widget.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace toadstudio {
namespace {

namespace fs = std::filesystem;
using namespace flexUI;

constexpr std::array names{"tree-search",    "palette-search", "quick-search",
                           "rename",         "classes",        "property-name",
                           "property-value", "binding-name",   "binding-expression",
                           "signal-name",    "receiver",       "slot",
                           "inline-text",    "runtime-search", "runtime-value",
                           "employee-name",  "employee-role",  "source-editor"};

constexpr auto xml = R"(
<ui name="ToadStudio">
  <div id="app">
    <rad-workbench id="workbench" tabindex="0" aria-label="ToadStudio RAD Workbench"/>
    <input id="tree-search" class="field" aria-label="Filter the project outline"/>
    <input id="palette-search" class="field" aria-label="Search components"/>
    <input id="quick-search" class="field" aria-label="Quick insert a component"/>
    <input id="rename" class="field" aria-label="Component ID"/>
    <div class="field code-viewport">
      <textarea id="classes" class="code" aria-label="Raw Tailwind classes"/>
    </div>
    <input id="property-name" class="field" aria-label="Property name"/>
    <input id="property-value" class="field" aria-label="Property value"/>
    <input id="binding-name" class="field" aria-label="Binding property"/>
    <input id="binding-expression" class="field" aria-label="Binding expression"/>
    <input id="signal-name" class="field" aria-label="Signal"/>
    <input id="receiver" class="field" aria-label="Signal receiver"/>
    <input id="slot" class="field" aria-label="Slot"/>
    <input id="inline-text" class="field" aria-label="Edit component text"/>
    <input id="runtime-search" class="field" aria-label="Search employees"/>
    <input id="runtime-value" class="field" aria-label="Runtime input"/>
    <input id="employee-name" class="field" aria-label="Employee name"/>
    <input id="employee-role" class="field" aria-label="Employee role"/>
    <div class="field code-viewport">
      <textarea id="source-editor" class="code" aria-label="XML or generated Toad source"/>
    </div>
  </div>
</ui>
)";

constexpr auto css = R"(
#app {
  width: 100%; height: 100%; position: relative; overflow: hidden;
  font-family: sans-serif;
  --input-bg: 0,0,0,0;
  --input-bg-hover: 0,0,0,0;
  --input-border: 0,0,0,0;
  --input-border-width: 0;
  --input-border-focus: .1,.68,.82,.7;
  --input-padding-x: 1;
  --textarea-bg: 0,0,0,0;
  --textarea-border: 0,0,0,0;
  --textarea-cursor: .13,.82,.93,1;
  --textarea-selection-bg: .18,.28,.52,.9;
}
#workbench { left: 0; top: 0; position: absolute; width: 100%; height: 100%; }
.field {
  position: absolute; display: none; z-index: 1; margin: 0; padding: 0; overflow: hidden;
  box-sizing: border-box; font-family: studio-cjk;
  font-size: var(--studio-field-size, var(--studio-ui-size, 14px));
  color: #f0f5ff;
}
.field.shown {
  display: flex; left: var(--x); top: var(--y);
  width: var(--w); height: var(--h);
}
.field > text, .code > text { color: #f0f5ff; }
.field > placeholder, .code > placeholder { color: #a7b9cf; }
.field > caret, .code > caret { background-color: #43d9ed; }
.code-viewport { overflow: auto; scrollbar-width: thin; flex-direction: column;
                 align-items: flex-start; }
.code { box-sizing: border-box; flex-shrink: 0; min-width: 100%; min-height: 100%;
        font-family: studio-code; padding: 6px 8px;
        font-size: var(--studio-raw-size, 14px); line-height: var(--studio-raw-line, 21px);
        tab-size: 2; --textarea-font-metrics: 1; }
#classes > text { color: #a3e9f6; }
#source-editor { font-size: var(--studio-editor-size, 16px); padding: 8px 12px;
                 line-height: var(--studio-editor-line, 25px); }
)";

fs::path font_settings_path() {
#ifdef _WIN32
  if (const auto *base = _wgetenv(L"LOCALAPPDATA"); base && *base)
    return fs::path(base) / "ToadStudio" / "fonts.json";
#else
  if (const auto *base = std::getenv("XDG_CONFIG_HOME"); base && *base)
    return fs::path(base) / "toadstudio" / "fonts.json";
  if (const auto *base = std::getenv("HOME"); base && *base)
    return fs::path(base) / ".config" / "toadstudio" / "fonts.json";
#endif
  return {};
}

FontSettings load_font_settings(const fs::path &path) {
  FontSettings settings;
  std::ifstream file(path);
  if (!file)
    return settings;
  const auto saved = Json::parse(file, nullptr, false);
  if (!saved.is_object())
    return settings;
  const auto read = [&](const char *name, int fallback, int low, int high) {
    const auto value = saved.find(name);
    if (value == saved.end() || !value->is_number_integer())
      return fallback;
    return static_cast<int>(std::clamp(value->get<double>(), double(low), double(high)));
  };
  settings.ui = read("ui_size", settings.ui, FontSettings::min_ui, FontSettings::max_ui);
  settings.editor = read("editor_size", settings.editor, FontSettings::min_editor,
                         FontSettings::max_editor);
  settings.gap = read("line_gap", settings.gap, FontSettings::min_gap, FontSettings::max_gap);
  return settings;
}

bool save_font_settings(const fs::path &path, const FontSettings &settings) {
  if (path.empty())
    return true;
  std::error_code error;
  fs::create_directories(path.parent_path(), error);
  if (error)
    return false;
  const Json saved{{"ui_size", settings.ui}, {"editor_size", settings.editor},
                   {"line_gap", settings.gap}};
  auto pending = path;
  pending += ".tmp-" + std::to_string(Clock::now().time_since_epoch().count());
  std::ofstream file(pending, std::ios::trunc);
  file << saved.dump(2) << '\n';
  file.close();
  if (file) {
    fs::rename(pending, path, error);
    if (!error)
      return true;
  }
  fs::remove(pending, error);
  return false;
}

void fonts(Box &box, const fs::path &directory) {
  const auto load = [&](const char *family, const fs::path &font) {
    if (fs::is_regular_file(font))
      box.register_font(family, font.string());
  };
#ifdef _WIN32
  if (const auto *base = std::getenv("WINDIR")) {
    const auto root = fs::path(base) / "Fonts";
    load("sans-serif", root / "segoeui.ttf");
    load("sans-serif-bold", root / "segoeuib.ttf");
    load("studio-mono", root / "consola.ttf");
    load("studio-mono-bold", root / "consolab.ttf");
    load(get_emoji_font_name(), root / "seguiemj.ttf");
  }
#else
  const fs::path root("/usr/share/fonts");
  load("sans-serif", root / "truetype/dejavu/DejaVuSans.ttf");
  load("sans-serif-bold", root / "truetype/dejavu/DejaVuSans-Bold.ttf");
  load("studio-mono", root / "truetype/dejavu/DejaVuSansMono.ttf");
  load(get_emoji_font_name(), root / "truetype/noto/NotoColorEmoji.ttf");
#endif
  const auto bundled = [&](const char *family, const char *file) {
    const auto path = directory / file;
    if (!fs::is_regular_file(path))
      throw std::runtime_error(std::string("Missing ToadStudio font: ") + file);
    box.register_font(family, path.string());
  };
  bundled("studio-cjk", "toadstudio-ui-sc.otf");
  bundled("studio-code", "toadstudio-code-sc.otf");
}

class App {
public:
  App(Box &box, Project &project, fs::path preferences = {})
      : view(project, controls()), box_(box), project_(project),
        preferences_(std::move(preferences)) {
    root_ = box_.get_by_id("app");
    surface_ = box_.query_selector("#workbench");
    if (!root_ || !surface_)
      throw std::runtime_error("Workbench did not mount");
    for (int i = 0; i < FieldCount; ++i) {
      auto *element = box_.query_selector("#" + std::string(names[i]));
      if (!element)
        throw std::runtime_error("Workbench field did not mount");
      elements_[i] = element;
      if (i == CodePane || i == Classes)
        values_[i] = element->widget_as<TextAreaWidget>();
      else
        values_[i] = element->widget_as<InputWidget>();
      if (!values_[i])
        throw std::runtime_error("Workbench field has the wrong widget");
    }
    view.synchronize_selection();
    sync_code();
    apply_fonts();
    repaint();
  }

  Workbench view;

  void repaint() { surface_->mark_paint_dirty(); }

  void frame(Clock::time_point now) {
    const auto offset = elements_[CodePane]->parent_elem()->scroll_y();
    bool dirty = offset != last_scroll_;
    last_scroll_ = offset;
    dirty |= project_.tick(now);
    dirty |= consume_edits();
    sync_code();
    if (dirty)
      repaint();
  }

  bool consume_edits() {
    bool dirty = false;
    for (int i = 0; i < FieldCount; ++i) {
      const auto &text = values_[i]->text_value();
      if (last_[i] == text)
        continue;
      last_[i] = text;
      if (i == CodePane || i == Classes)
        elements_[i]->mark_layout_dirty();
      view.field_changed(static_cast<Field>(i), text);
      dirty = true;
    }
    return dirty;
  }
  void sync_code() {
    const auto actual = view.code_text();
    if (values_[CodePane]->text_value() != actual)
      write(CodePane, actual);
    auto *editor = elements_[CodePane]->widget_as<TextAreaWidget>();
    const bool readonly = project_.state.code != WorkbenchState::Code::Xml;
    if (editor->is_readonly() != readonly)
      editor->set_readonly(readonly);
  }

  void layout_fields() {
    for (int i = 0; i < FieldCount; ++i) {
      auto &el = *elements_[i];
      auto &placement = i == CodePane || i == Classes ? *el.parent_elem() : el;
      const auto &spec = view.fields()[i];
      const auto rect = spec.area;
      if (rect.w <= 0 || rect.h <= 0) {
        if (box_.focused_element() == &el)
          box_.set_focus(surface_);
        placement.remove_class("shown");
        continue;
      }
      if (placeholders_[i] != spec.placeholder) {
        placeholders_[i] = spec.placeholder;
        if (i == CodePane || i == Classes)
          el.widget_as<TextAreaWidget>()->set_placeholder(spec.placeholder);
        else
          el.widget_as<InputWidget>()->set_placeholder(spec.placeholder);
      }
      placement.add_class("shown");
      placement.set_custom_property("--x", px(rect.x));
      placement.set_custom_property("--y", px(rect.y));
      placement.set_custom_property("--w", px(rect.w));
      placement.set_custom_property("--h", px(rect.h));
      if (spec.font_size > 0)
        placement.set_custom_property("--studio-field-size", px(spec.font_size));
      else
        placement.remove_custom_property("--studio-field-size");
    }
    if (focus_ != FieldCount && view.fields()[focus_].area.w > 0) {
      box_.set_focus(elements_[focus_]);
      focus_ = FieldCount;
    }
  }

  void paint(const Element &element, RenderCommandList &commands) {
    view.paint(element.width(), element.height(), commands);
  }

  bool input(const Event &event) {
    if (consume_edits())
      repaint();
    const auto old_fonts = project_.state.fonts;
    const bool handled = view.event(event);
    if (handled) {
      if (!(old_fonts == project_.state.fonts)) {
        apply_fonts();
        project_.state.notice = save_font_settings(preferences_, project_.state.fonts)
                                    ? "已更新字体设置"
                                    : "无法保存字体设置";
      }
      sync_code();
      repaint();
    }
    return handled;
  }

  void field_event(Element &element, const Event &event) {
    if (event.target != &element)
      return;
    if (event.type == EventType::MouseWheel) {
      if (&element == elements_[InlineText] || &element == elements_[RuntimeSearch] ||
          &element == elements_[RuntimeValue])
        input(event);
      return;
    }
    if (event.type != EventType::KeyDown)
      return;
    if (consume_edits())
      repaint();
    for (int i = 0; i < FieldCount; ++i) {
      if (elements_[i] != &element)
        continue;
      if (event.key == KeyCode::Enter && i != CodePane && i != Classes) {
        view.field_submit(static_cast<Field>(i));
        sync_code();
        repaint();
      } else if (event.key == KeyCode::Escape || event.key == KeyCode::F9 ||
                 event.key == KeyCode::F5) {
        input(event);
      }
      break;
    }
  }

private:
  Box &box_;
  Project &project_;
  fs::path preferences_;
  Element *root_ = nullptr;
  Element *surface_ = nullptr;
  std::array<Element *, FieldCount> elements_{};
  std::array<TextValueWidget *, FieldCount> values_{};
  std::array<std::string, FieldCount> last_{}, placeholders_{};
  Field focus_ = FieldCount;
  float last_scroll_ = 0;

  static std::string px(float v) { return std::to_string(v) + "px"; }

  void apply_fonts() {
    const auto &font = project_.state.fonts;
    const int raw_size = std::max(12, font.editor - 2);
    root_->set_custom_property("--studio-ui-size", px(font.ui));
    root_->set_custom_property("--studio-editor-size", px(font.editor));
    root_->set_custom_property("--studio-editor-line", px(font.editor_line_height()));
    root_->set_custom_property("--studio-raw-size", px(raw_size));
    root_->set_custom_property("--studio-raw-line", px(raw_size + font.gap - 2));
  }

  void write(Field field, std::string value) {
    auto *widget = values_[field];
    if (!widget || widget->text_value() == value)
      return;
    widget->set_text_value(value);
    last_[field] = std::move(value);
    if (field == CodePane || field == Classes)
      elements_[field]->mark_layout_dirty();
    repaint();
  }

  Controls controls() {
    return {[this](Field field) { return values_[field]->text_value(); },
            [this](Field field, std::string value) { write(field, std::move(value)); },
            [this](Field field) { focus_ = field; },
            [this](const std::string &text, const char *font, float size, bool bold) {
              flex::TextMetrics metrics{};
              return box_.measure_text(text, font, size, bold, metrics)
                         ? metrics.width
                         : size * .55f * flexUI::utf8_scalar_count(text);
            },
            [this] {
              const auto &element = *elements_[CodePane];
              const auto *style = element.computed_style;
              const float scroll = element.parent_elem()->scroll_y();
              if (!style)
                return CodeViewport{scroll};
              return CodeViewport{scroll, style->padding[0], resolve_line_height(style)};
            }};
  }
};

void require(bool okay, const char *reason) {
  if (!okay)
    throw std::runtime_error(reason);
}

void verify(GCanvasWindowHost &host, App &app, Project &project, const fs::path &preferences) {
  const auto pump = [&] {
    app.frame(Clock::now());
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
    app.layout_fields();
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
  };
  const auto dispatch = [&](Event event) {
    require(static_cast<bool>(host.application().dispatch_event(event)), "Native input failed");
  };
  const auto click = [&](float x, float y) {
    dispatch(Event::mouse_move(x, y));
    dispatch(Event::mouse_down(x, y));
    dispatch(Event::mouse_up(x, y));
    pump();
  };
  const auto fill = [&](Field field, std::string text, bool select = false) {
    const auto r = app.view.fields()[field].area;
    require(r.w > 0, "Expected field is hidden");
    click(r.x + 7, r.y + 8);
    if (select)
      dispatch(Event::key_down(KeyCode::A, static_cast<int>(KeyMod::Control)));
    dispatch(Event::text_input(std::move(text)));
    pump();
  };

  pump();
  require(app.view.fields()[CodePane].area.w > 0 && project.state.selection.id == "btnSync",
          "Default split workspace did not mount");
  auto &box = host.application().box();
  const auto canvas_bounds = [&]() -> Rect {
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      if (const auto *rect = std::get_if<DrawRectCommand>(&command);
          rect && rect->stroke.type == Paint::Type::Solid && rect->stroke.color == rgb(0x364865))
        return {rect->x, rect->y, rect->width, rect->height};
    }
    throw std::runtime_error("The design canvas did not paint");
  };
  const auto default_canvas = canvas_bounds();
  click(1042, 60);
  const auto zoomed_canvas = canvas_bounds();
  require(project.state.zoom == 110 && std::abs(zoomed_canvas.w - default_canvas.w * 1.1f) < .1f &&
              std::abs(zoomed_canvas.h - default_canvas.h * 1.1f) < .1f,
          "Canvas zoom did not scale both dimensions");

  GCanvasApplicationInputRouter native_input(host.application());
  const auto native = [](GCanvasApplicationInputResult result) {
    require(static_cast<bool>(result), "Native zoom input failed");
  };
  native(native_input.mouse_move({700, 300}));
  native(native_input.key({gcanvas::KEY_LEFT_CONTROL, 0, gcanvas::ACTION_PRESS,
                           gcanvas::KEY_MOD_CONTROL, {}}));
  native(native_input.scroll({0, 4}));
  native(native_input.key({gcanvas::KEY_LEFT_CONTROL, 0, gcanvas::ACTION_RELEASE,
                           static_cast<gcanvas::keyboard_mod>(0), {}}));
  pump();
  const auto wheel_canvas = canvas_bounds();
  require(project.state.zoom == 150 &&
              std::abs((700 - wheel_canvas.x) / wheel_canvas.w -
                       (700 - zoomed_canvas.x) / zoomed_canvas.w) < .001f &&
              std::abs((300 - wheel_canvas.y) / wheel_canvas.h -
                       (300 - zoomed_canvas.y) / zoomed_canvas.h) < .001f,
          "Ctrl+wheel did not keep the canvas point under the pointer");
  native(native_input.scroll({0, -1}));
  pump();
  const auto scrolled_canvas = canvas_bounds();
  require(project.state.zoom == 150 && scrolled_canvas.y < wheel_canvas.y,
          "Releasing Ctrl did not restore vertical scrolling");
  dispatch(Event::mouse_down(700, 300, MouseButton::Middle));
  dispatch(Event::mouse_move(636, 324));
  dispatch(Event::mouse_up(636, 324, MouseButton::Middle));
  pump();
  const auto panned_canvas = canvas_bounds();
  require(std::abs(panned_canvas.x - scrolled_canvas.x + 64) < .1f &&
              std::abs(panned_canvas.y - scrolled_canvas.y - 24) < .1f,
          "Middle-drag did not pan the zoomed canvas on both axes");
  native(native_input.scroll({-10, 0}));
  pump();
  RenderCommandList panned_commands(box.renderer_capabilities());
  app.paint(*box.get_by_id("workbench"), panned_commands);
  const auto &visible_commands = panned_commands.commands();
  const auto edit_label = std::find_if(visible_commands.begin(), visible_commands.end(),
                                       [](const RenderCommand &command) {
    const auto *text = std::get_if<DrawTextCommand>(&command);
    return text && text->text == "编辑用户";
  });
  require(edit_label != visible_commands.end(), "Zoomed canvas lost its right-hand button");
  const auto &edit_position = std::get<DrawTextCommand>(*edit_label);
  click(edit_position.x + edit_position.size / 2, edit_position.y + edit_position.size / 2);
  require(project.state.selection.id == "btnEdit", "Canvas hit testing did not follow the pan");
  click(1083, 60);
  require(project.state.zoom == 100 && std::abs(canvas_bounds().x - default_canvas.x) < .1f,
          "Fit did not return the canvas to the available viewport");
  click(955, 60);
  require(project.state.zoom == 90, "Zoom out did not change the canvas scale");
  click(998, 60);
  require(project.state.zoom == 100, "Clicking the percentage did not reset the canvas");
  project.select(user_page, "btnSync");
  app.view.synchronize_selection();
  app.repaint();
  pump();

  const auto design_fonts = [&] {
    constexpr std::array captions{"工号", "编辑用户", "搜索姓名、部门或工号"};
    std::array<float, captions.size()> sizes{};
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      if (const auto *text = std::get_if<DrawTextCommand>(&command)) {
        for (size_t i = 0; i < captions.size(); ++i) {
          if (text->text == captions[i])
            sizes[i] = text->size;
        }
      }
    }
    require(std::all_of(sizes.begin(), sizes.end(), [](float size) { return size > 0; }),
            "Expected design labels are missing");
    return sizes;
  };
  const auto original_source = project.active().source;
  const auto default_design_fonts = design_fonts();
  click(1181, 21);
  require(project.state.font_settings_open, "Font settings did not open");
  for (int size = FontSettings::default_ui; size < FontSettings::max_ui; ++size)
    click(900, 382);
  click(900, 430);
  click(900, 478);
  const FontSettings larger{FontSettings::max_ui, FontSettings::default_editor + 1,
                            FontSettings::default_gap + 1};
  require(project.state.fonts == larger, "Font controls did not update all three values");
  require(load_font_settings(preferences) == larger, "Font settings did not persist");
  click(887, 644);
  require(!project.state.font_settings_open, "Done did not close font settings");
  const auto &changed_source = *box.get_by_id("source-editor")->computed_style;
  const auto &changed_input = *box.get_by_id("tree-search")->computed_style;
  require(changed_source.font_size == larger.editor && changed_input.font_size == larger.ui &&
              resolve_line_height(&changed_source) == larger.editor_line_height(),
          "Updated font settings did not reach the native fields");
  const auto larger_design_fonts = design_fonts();
  for (size_t i = 0; i < larger_design_fonts.size(); ++i) {
    require(std::abs(larger_design_fonts[i] - default_design_fonts[i] -
                     (larger.ui - FontSettings::default_ui)) < 0.01f,
            "The design canvas did not adopt the interface font size");
  }
  require(project.active().source == original_source, "Font settings rewrote the design XML");
  click(1181, 21);
  click(573, 644);
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  require(!project.state.font_settings_open && project.state.fonts == FontSettings{} &&
              load_font_settings(preferences) == FontSettings{},
          "Reset did not restore the original typography");
  require(design_fonts() == default_design_fonts, "Reset did not restore design fonts");

  const auto area = app.view.fields()[CodePane].area;
  auto *source_viewport = box.get_by_id("source-editor")->parent_elem();
  require(std::abs(source_viewport->width() - area.w) < 0.1f &&
              std::abs(source_viewport->height() - area.h) < 0.1f,
          "Source viewport exceeds its panel");
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, -1, 0));
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, 0, -1));
  pump();
  require(source_viewport->scroll_x() > 0 && source_viewport->scroll_y() > 0,
          "Native source viewport could not scroll in both directions");
  source_viewport->set_scroll_offset(0, 0);
  pump();

  for (const auto *id : {"source-editor", "classes"}) {
    auto *field = box.get_by_id(id);
    require(field && field->computed_style, "Code field did not mount");
    const auto &style = *field->computed_style;
    const bool source = std::string_view(id) == "source-editor";
    require(style.font_size >= (source ? 16 : 14) &&
                resolve_line_height(&style) >= (source ? 25 : 21),
            "Code typography is too small");
    const auto measure = [&](const std::string &text) {
      flex::TextMetrics metrics;
      require(box.measure_text(text, style.font_family, style.font_size, false, metrics),
              "Code font could not be measured");
      return metrics.width;
    };
    const float column = style.font_size * 0.5f;
    for (const auto *text : {"iiii", "WWWW", "    ", "中文"}) {
      require(std::abs(measure(text) - 4 * column) < 0.01f, "Code font broke column alignment");
    }

    auto *editor = field->widget_as<TextAreaWidget>();
    const auto original = editor->text_value();
    const int cursor = editor->cursor_position();
    editor->set_text("iW \t中");
    const auto caret_x = [&](int byte) {
      editor->set_cursor_position(byte);
      float x = 0, y = 0, width = 0, height = 0;
      editor->get_caret_rect(*field, x, y, width, height);
      return x;
    };
    const float start = caret_x(0);
    const std::array<int, 5> bytes{1, 2, 3, 4, 7};
    const std::array<int, 5> columns{1, 2, 3, 5, 7};
    for (size_t i = 0; i < bytes.size(); ++i) {
      require(std::abs(caret_x(bytes[i]) - start - columns[i] * column) < 0.01f,
              "Code caret drifted from the font columns");
    }
    editor->set_text(original);
    editor->set_cursor_position(cursor);
  }
  const auto valid = project.active().source;
  const float previous_scroll_range = source_viewport->max_scroll_x();
  fill(CodePane, "<ui>" + std::string(300, 'x'), true);
  require(!project.active().error.empty(), "Malformed XML did not show a diagnostic");
  require(source_viewport->max_scroll_x() > previous_scroll_range,
          "Source edits did not update the horizontal scroll range");
  require(static_cast<bool>(project.node(user_page, "btnSync")),
          "Invalid XML lost the last valid canvas");
  fill(CodePane, valid, true);
  require(project.active().error.empty(), "Restored XML did not validate");

  click(945, 242);
  click(945, 242);
  require(app.view.fields()[InlineText].area.w > 0, "Double-click did not open inline editing");
  require(app.view.fields()[InlineText].font_size > 0 &&
              box.get_by_id("inline-text")->computed_style->font_size ==
                  app.view.fields()[InlineText].font_size,
          "Inline editing did not adopt the canvas font size");
  fill(InlineText, "立即同步成员", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(prop(project.node(user_page, "btnSync"), "text") == "立即同步成员",
          "Inline editing did not update the XML");
  fill(Rename, "btnRefresh", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(static_cast<bool>(project.node(user_page, "btnRefresh")),
          "Native renaming did not update XML");
  require(project.active().source.find("sender=\"btnRefresh\"") != std::string::npos,
          "Renaming broke its signal connection");
  click(362, 22);
  require(project.state.quick, "Quick insert did not open");
  fill(QuickSearch, "PanelRow");
  if (project.state.quick) {
    fill(QuickSearch, "Flex Row", true);
    dispatch(Event::key_down(KeyCode::Enter));
    pump();
  }
  require(!project.state.quick && project.state.selection.id == "panelRow",
          "Quick insert did not update the tree");
  require(project.active().source.find("panelRow") != std::string::npos,
          "Inserted component absent from XML");
  require(project.duplicate() && project.move(-1) && project.remove(),
          "Structural editing did not reach the document");
  require(project.restore(true) && project.restore(false),
          "Designer history could not restore edits");
  project.select(user_page, "btnRefresh");
  require(project.property("text", "同步成员") && project.binding("enabled", "!userApi.isPending"),
          "Inspector properties could not update the document");
  project.state.variant = "hover";
  require(project.set_style_group("background", "bg-indigo-500"), "Variant is not editable");
  require(project.active().source.find("custom-keep") != std::string::npos,
          "Editing Tailwind slots discarded an unrelated class");
  require(project.connect("onPressed", "$controller", "handlePressed()"),
          "Signal connection not added");
  require(project.controller().find("async handlePressed") != std::string::npos &&
              project.types().find("btnRefresh: Native.Button") != std::string::npos,
          "Generated scaffolds do not reflect XML edits");
  app.view.synchronize_selection();
  app.repaint();
  pump();

  click(1343, 21);
  require(project.state.live, "Native runtime control did not enter preview");
  require(box.get_by_id("runtime-search")->computed_style->font_size == default_design_fonts[2],
          "Runtime input did not adopt the canvas font size");
  fill(RuntimeSearch, "林");
  require(project.state.search == "林", "Native runtime search did not retain Unicode input");
  project.state.modal_open = true;
  app.repaint();
  pump();
  fill(UserName, "林知夏", true);
  fill(UserRole, "资深架构师", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(!project.state.modal_open && project.users.front().role == "资深架构师",
          "Runtime employee dialog did not save through the native form");
  project.sync();
  require(project.tick(Clock::now() + 1s), "Runtime sync did not complete");
  std::cout << "ToadStudio native XML round trip, components, styles, bindings, signals and "
               "runtime preview passed\n";
}

} // namespace
} // namespace toadstudio

int main(int argc, char **argv) {
  using namespace toadstudio;
  using namespace flexUI;
  try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool smoke = mode == "--smoke";
    const auto asset = fs::absolute(argv[0]).parent_path() / "toadstudio-project.json";
    std::ifstream stream(asset);
    if (!stream)
      throw std::runtime_error("Project fixture is missing");
    Project project(Json::parse(stream));
    struct SmokeSettingsFile {
      fs::path path;
      ~SmokeSettingsFile() {
        if (!path.empty()) {
          std::error_code error;
          fs::remove(path, error);
        }
      }
    } smoke_settings{smoke ? fs::temp_directory_path() /
                                 ("toadstudio-fonts-" +
                                  std::to_string(Clock::now().time_since_epoch().count()) + ".json")
                           : fs::path{}};
    const auto preferences = smoke ? smoke_settings.path : font_settings_path();
    if (!smoke && !preferences.empty())
      project.state.fonts = load_font_settings(preferences);
    if (mode == "--live")
      project.toggle_live();
    App *app = nullptr;
    auto registry = WidgetRegistry::builtins();
    const auto error = registry.register_widget("rad-workbench", [&](const UiNodeDefinition &) {
      NativeCanvasWidget::Callbacks callbacks;
      callbacks.paint = [&](const Element &element, RenderCommandList &commands) {
        if (app)
          app->paint(element, commands);
      };
      callbacks.input = [&](NativeCanvasWidget &widget, const Event &event, Element &) {
        if (!app)
          return false;
        const bool handled = app->input(event);
        if (handled && event.type == EventType::MouseDown)
          widget.request_pointer_capture();
        return handled;
      };
      return std::make_unique<NativeCanvasWidget>(std::move(callbacks));
    });
    if (error)
      throw std::runtime_error(error.message);
    DesktopApplicationBuilder builder;
    builder.widget_registry(std::move(registry)).xml_entry(xml).stylesheet(css);
    GCanvasWindowHostConfig config;
    config.window.title = "ToadStudio RAD — EnterpriseAdmin";
    config.window.width = 1440;
    config.window.height = 980;
    config.window.native_pixel_size = true;
    config.window.visible = !smoke;
    config.window.backend = gcanvas::Backend::Vulkan;
    auto built = GCanvasWindowHost::create(config, std::move(builder));
    if (!built)
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    auto &box = built.host->application().box();
    fonts(box, asset.parent_path());
    App editor(box, project, preferences);
    app = &editor;
    box.set_event_callback([&](Element &element, const Event &event) {
      if (app)
        app->field_event(element, event);
    });
    if (smoke) {
      verify(*built.host, editor, project, preferences);
      app = nullptr;
      require(static_cast<bool>(built.host->request_close()), "Workbench close failed");
      require(static_cast<bool>(built.host->pump_once(0)), "Workbench shutdown failed");
      return 0;
    }
    auto previous = Clock::now();
    while (built.host->application().state() != DesktopApplicationState::Shutdown) {
      const auto now = Clock::now();
      editor.frame(now);
      const auto result =
          built.host->pump_once(std::chrono::duration<double>(now - previous).count());
      if (!result)
        throw std::runtime_error(result.error.message);
      if (built.host->application().state() == DesktopApplicationState::Shutdown)
        break;
      editor.layout_fields();
      previous = now;
      std::this_thread::sleep_for(16ms);
    }
    app = nullptr;
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "ToadStudio: " << error.what() << '\n';
    return 1;
  }
}
