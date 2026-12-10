#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
  #undef interface
#endif

#include "project.h"
#include "workbench.h"
#include "preview.h"
#include <ned_embed.h>

#include <flexUI/element.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/native_canvas_widget.h>
#include <flexUI/text_layout.h>
#include <flexUI/text_util.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/select_widget.h>
#include <flexUI/widgets/textarea_widget.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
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
                           "inline-text",    "source-editor"};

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
    <ned-editor id="source-editor" class="field" focusable="true" aria-label="XML and Toad source"/>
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
#source-editor {
  font-family: NedMono;
  font-size: var(--studio-editor-size, 16px);
  line-height: var(--studio-editor-line, 25px);
  --ned-text: #f0f5ff;
  --ned-muted: #a7b9cf;
  --ned-accent: #22d3ee;
  --ned-selection: #2e4785;
  --ned-active-line: #111a2c;
  --ned-gutter-bg: #10192b;
  --ned-marked-line: #143a58;
  --ned-comment: #91a2bd;
  --ned-keyword: #cbb3ff;
  --ned-string: #a3e6ae;
  --ned-number: #f6bd89;
  --ned-function: #93c5fd;
  --ned-type: #67e8f9;
  --ned-property: #c8caff;
  --ned-constant: #f6bd89;
  --ned-operator: #b6c5e1;
  --ned-punctuation: #a7b9cf;
  --ned-special: #fdacd3;
}
#source-editor:focus-visible { outline: 1px solid #22d3ee; }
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

bool write_json(const fs::path &path, const Json &data) {
  if (path.empty())
    return true;
  std::error_code error;
  if (path.has_parent_path()) fs::create_directories(path.parent_path(), error);
  if (error)
    return false;
  auto pending = path;
  pending += ".tmp-" + std::to_string(Clock::now().time_since_epoch().count());
  std::ofstream file(pending, std::ios::trunc);
  file << data.dump(2) << '\n';
  file.close();
  if (file) {
    fs::rename(pending, path, error);
    if (!error)
      return true;
  }
  fs::remove(pending, error);
  return false;
}

bool save_font_settings(const fs::path &path, const FontSettings &settings) {
  return write_json(path, {{"ui_size", settings.ui}, {"editor_size", settings.editor},
                           {"line_gap", settings.gap}});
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
    if (!box.register_font(family, path.string()))
      throw std::runtime_error(std::string("Could not register ToadStudio font: ") + file);
  };
  bundled("studio-cjk", "toadstudio-ui-sc.otf");
  bundled("studio-code", "toadstudio-code-sc.otf");
}

class App {
public:
  App(Box &box, Project &project, fs::path preferences, fs::path project_path,
      const fs::path &assets, bool visible_preview)
      : view(project, controls()), box_(box), project_(project),
        preferences_(std::move(preferences)), project_path_(std::move(project_path)),
        saved_revision_(project.revision), observed_revision_(project.revision),
        preview_(project, [assets](Box &preview_box) { fonts(preview_box, assets); },
                 visible_preview) {
    root_ = box_.get_by_id("app");
    surface_ = box_.query_selector("#workbench");
    if (!root_ || !surface_)
      throw std::runtime_error("Workbench did not mount");
    for (int i = 0; i < FieldCount; ++i) {
      auto *element = box_.query_selector("#" + std::string(names[i]));
      if (!element)
        throw std::runtime_error("Workbench field did not mount");
      elements_[i] = element;
      if (i == CodePane) {
        source_editor_ = element->widget_as<ned::EditorWidget>();
        if (!source_editor_)
          throw std::runtime_error("NED source editor did not mount");
        continue;
      }
      if (i == Classes)
        values_[i] = element->widget_as<TextAreaWidget>();
      else
        values_[i] = element->widget_as<InputWidget>();
      if (!values_[i])
        throw std::runtime_error("Workbench field has the wrong widget");
    }
    source_editor_->set_shortcut([this](const Event &event) {
      return (save_key(event) || event.key == KeyCode::Escape || event.key == KeyCode::F9) &&
             input(event);
    });
    source_editor_->set_error_handler([this](const std::string &error) {
      project_.state.notice = error;
      repaint();
    });
    view.synchronize_selection();
    sync_code();
    apply_fonts();
    repaint();
  }

  ~App() {
    source_editor_->set_shortcut({});
    source_editor_->set_error_handler({});
  }

  Workbench view;

  Box *preview_box() const { return preview_.box(); }

  void repaint() { surface_->mark_paint_dirty(); }

  bool save(bool explicit_request = false) {
    if (!explicit_request && saved_revision_ == project_.revision) return true;
    const bool written = !project_path_.empty() && write_json(project_path_, project_.snapshot());
    if (written) saved_revision_ = project_.revision;
    if (explicit_request || !written) {
      project_.state.notice = written ? "工程已保存" : "无法保存工程";
      repaint();
    }
    return written;
  }

  void frame(Clock::time_point now) {
    bool dirty = consume_edits();
    sync_code();
    dirty |= update_preview(now);
    if (observed_revision_ != project_.revision) {
      observed_revision_ = project_.revision;
      save_due_ = now + 500ms;
    }
    if (save_due_ != Clock::time_point{} && now >= save_due_) {
      save_due_ = {};
      save();
    }
    if (dirty)
      repaint();
  }

  bool consume_edits() {
    bool dirty = false;
    for (int i = 0; i < FieldCount; ++i) {
      if (i == CodePane)
        continue;
      const auto &text = values_[i]->text_value();
      if (last_[i] == text)
        continue;
      last_[i] = text;
      if (i == Classes)
        elements_[i]->mark_layout_dirty();
      view.field_changed(static_cast<Field>(i), text);
      dirty = true;
    }
    if (const auto *document = source_editor_->document();
        document && document->state.version != source_version_) {
      source_version_ = document->state.version;
      last_[CodePane] = document->state.join();
      view.field_changed(CodePane, last_[CodePane]);
      dirty = true;
    }
    return dirty;
  }
  void sync_code() {
    using Code = WorkbenchState::Code;
    const auto &state = project_.state;
    const bool switched = !source_editor_->document() || source_mode_ != state.code ||
                          source_file_ != state.selection.doc;
    if (switched || source_revision_ != project_.revision) {
      auto actual = view.code_text();
      if (switched || actual != last_[CodePane]) {
        auto document = std::make_shared<ned::Document>(
            box_.clipboard_port(), fs::path{}, actual, state.code == Code::Xml ? "xml" : "toad");
        document->read_only = state.code == Code::Types;
        if (!switched) {
          const auto &previous = *source_editor_->document();
          const auto offset = previous.state.offsetFromRowCol(previous.view.row, previous.view.column);
          int row = 0, column = 0;
          document->state.rowColFromOffset(std::min(offset, document->state.byteSize()), row, column);
          document->scroll_x = previous.scroll_x;
          document->scroll_y = previous.scroll_y;
          document->commands.setCursor(row, column, false);
        }
        source_version_ = document->state.version;
        source_editor_->set_document(std::move(document));
        last_[CodePane] = std::move(actual);
      }
    } else if (source_selection_ == state.selection.id) {
      return;
    }
    source_mode_ = state.code;
    source_file_ = state.selection.doc;
    source_selection_ = state.selection.id;
    source_revision_ = project_.revision;

    const auto &source = last_[CodePane];
    const auto id_at = source_mode_ == Code::Xml && !source_selection_.empty()
                           ? source.find("id=\"" + source_selection_ + "\"")
                           : std::string::npos;
    source_editor_->set_marked_line(id_at == std::string::npos ? -1 :
        static_cast<int>(std::count(source.begin(), source.begin() + id_at, '\n')));
  }

  void layout_fields() {
    for (int i = 0; i < FieldCount; ++i) {
      auto &el = *elements_[i];
      auto &placement = i == Classes ? *el.parent_elem() : el;
      const auto &spec = view.fields()[i];
      const auto rect = spec.area;
      if (rect.w <= 0 || rect.h <= 0) {
        if (box_.focused_element() == &el)
          box_.set_focus(surface_);
        placement.remove_class("shown");
        continue;
      }
      if (i != CodePane && placeholders_[i] != spec.placeholder) {
        placeholders_[i] = spec.placeholder;
        if (i == Classes)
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
    if (save_key(event)) {
      if (!event.repeat) save(true);
      return true;
    }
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
    if (event.target != &element || &element == elements_[CodePane])
      return;
    if (event.type == EventType::MouseWheel) {
      if (&element == elements_[InlineText])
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
      if (event.key == KeyCode::Enter && i != Classes) {
        view.field_submit(static_cast<Field>(i));
        sync_code();
        repaint();
      } else if (save_key(event) || event.key == KeyCode::Escape || event.key == KeyCode::F9) {
        input(event);
      }
      break;
    }
  }

private:
  Box &box_;
  Project &project_;
  fs::path preferences_;
  fs::path project_path_;
  std::uint64_t saved_revision_, observed_revision_;
  Clock::time_point save_due_{};
  Preview preview_;
  Clock::time_point preview_tick_{};
  Element *root_ = nullptr;
  Element *surface_ = nullptr;
  std::array<Element *, FieldCount> elements_{};
  std::array<TextValueWidget *, FieldCount> values_{};
  std::array<std::string, FieldCount> last_{}, placeholders_{};
  Field focus_ = FieldCount;
  ned::EditorWidget *source_editor_ = nullptr;
  WorkbenchState::Code source_mode_ = WorkbenchState::Code::Xml;
  std::string source_file_, source_selection_;
  std::uint64_t source_revision_ = 0;
  int source_version_ = 0;

  static std::string px(float v) { return std::to_string(v) + "px"; }

  static bool save_key(const Event &event) {
    return event.type == EventType::KeyDown && event.key == KeyCode::S &&
           (event.mods & static_cast<int>(KeyMod::Control)) != 0;
  }

  bool update_preview(Clock::time_point now) {
    if (!project_.state.live) {
      if (!preview_.box()) return false;
      preview_.close();
      return true;
    }
    if (!preview_.box()) {
      const auto error = preview_.open(project_.state.runtime_doc);
      if (!error.empty()) {
        preview_.close();
        project_.state.live = false;
        project_.state.notice = error;
        return true;
      }
      preview_tick_ = now;
    }
    const auto error = preview_.pump(std::chrono::duration<double>(now - preview_tick_).count());
    preview_tick_ = now;
    if (error.empty() && preview_.box()) return false;
    preview_.close();
    project_.state.live = false;
    project_.state.notice = error.empty() ? "运行预览已关闭" : error;
    return true;
  }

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
    if (field == Classes)
      elements_[field]->mark_layout_dirty();
    repaint();
  }

  Controls controls() {
    return {[this](Field field) {
              return field == CodePane ? source_editor_->text() : values_[field]->text_value();
            },
            [this](Field field, std::string value) { write(field, std::move(value)); },
            [this](Field field) { focus_ = field; },
            [this](const std::string &text, const char *font, float size, bool bold) {
              stun::graphics::TextMetrics metrics{};
              return box_.measure_text(text, font, size, bold, metrics)
                         ? metrics.width
                         : size * .55f * flexUI::utf8_scalar_count(text);
            },
            [this] { save(true); }};
  }
};

void require(bool okay, const char *reason) {
  if (!okay)
    throw std::runtime_error(reason);
}

void verify(GCanvasWindowHost &host, App &app, Project &project, const fs::path &preferences,
            const fs::path &project_path) {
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
  const auto initial_width = project.state.stage_width;
  const auto handle_x = default_canvas.right() + 6;
  const auto handle_y = default_canvas.y + default_canvas.h * 0.46f + 20;
  box.set_focus(box.get_by_id("workbench"));
  dispatch(Event::mouse_down(handle_x, handle_y));
  box.set_focus(nullptr);
  dispatch(Event::mouse_move(handle_x - 45, handle_y));
  require(project.state.stage_width == initial_width,
          "Losing focus left canvas resizing active");
  pump();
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

  const auto canvas_text = [&](std::string_view caption) -> DrawTextCommand {
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      const auto *text = std::get_if<DrawTextCommand>(&command);
      if (text && text->text == caption)
        return *text;
    }
    throw std::runtime_error("Drop target is missing from the design canvas");
  };
  const auto frame_before = canvas_bounds();
  const auto frame_revision = project.revision;
  const float title_x = frame_before.x + 82, title_y = frame_before.y + 15;
  const auto moved_by = [](Rect before, Rect after, float dx, float dy) {
    return std::abs(after.x - before.x - dx) < .1f &&
           std::abs(after.y - before.y - dy) < .1f &&
           std::abs(after.w - before.w) < .1f && std::abs(after.h - before.h) < .1f;
  };
  dispatch(Event::mouse_down(title_x, title_y));
  dispatch(Event::mouse_move(title_x + 48, title_y + 31));
  pump();
  require(moved_by(frame_before, canvas_bounds(), 48, 31),
          "The design frame did not follow its title bar");
  dispatch(Event::key_down(KeyCode::Escape));
  dispatch(Event::mouse_up(title_x + 48, title_y + 31));
  pump();
  require(moved_by(frame_before, canvas_bounds(), 0, 0) && !box.capturing_element(),
          "Escape did not cancel the frame movement and release capture");
  dispatch(Event::mouse_down(title_x, title_y));
  dispatch(Event::mouse_move(title_x + 48, title_y + 31));
  dispatch(Event::mouse_up(title_x + 48, title_y + 31));
  pump();
  const auto moved_frame = canvas_bounds();
  require(moved_by(frame_before, moved_frame, 48, 31) && project.revision == frame_revision,
          "Releasing the frame moved its XML or changed its canvas placement");
  const auto moved_button = canvas_text("编辑用户");
  click(moved_button.x + moved_button.size / 2, moved_button.y + moved_button.size / 2);
  require(project.state.selection.id == "btnEdit", "Control hit testing did not follow the frame");

  const float anchor_x = moved_frame.x + moved_frame.w * .45f;
  const float anchor_y = moved_frame.y + moved_frame.h * .30f;
  auto zoom = Event::mouse_wheel(anchor_x, anchor_y, 0, 1);
  zoom.mods = static_cast<int>(KeyMod::Control);
  dispatch(zoom);
  pump();
  const auto moved_and_zoomed = canvas_bounds();
  require(project.state.zoom == 110 &&
              std::abs((anchor_x - moved_and_zoomed.x) / moved_and_zoomed.w - .45f) < .001f &&
              std::abs((anchor_y - moved_and_zoomed.y) / moved_and_zoomed.h - .30f) < .001f,
          "Zoom lost its pointer anchor after moving the frame");
  const float zoomed_title_x = moved_and_zoomed.x + 82;
  const float zoomed_title_y = moved_and_zoomed.y + 15;
  dispatch(Event::mouse_down(zoomed_title_x, zoomed_title_y));
  dispatch(Event::mouse_move(zoomed_title_x - 27, zoomed_title_y - 13));
  dispatch(Event::mouse_up(zoomed_title_x - 27, zoomed_title_y - 13));
  pump();
  require(moved_by(moved_and_zoomed, canvas_bounds(), -27, -13),
          "A zoomed frame changed position when its title bar was released");
  click(1083, 60);
  require(project.state.zoom == 100 && moved_by(frame_before, canvas_bounds(), 0, 0),
          "Fit did not restore the original frame placement");

  const auto before_drag = project.active().source;
  const auto revision = project.revision;
  const auto edit_target = canvas_text("编辑用户");
  const float drop_x = edit_target.x + edit_target.size * 3.2f;
  const float drop_y = edit_target.y + edit_target.size / 2;
  dispatch(Event::mouse_down(945, 242));
  dispatch(Event::mouse_move(drop_x, drop_y));
  require(project.active().source == before_drag, "Dragging mutated XML before release");
  dispatch(Event::key_down(KeyCode::Escape));
  require(!box.capturing_element(), "Cancelling a widget drag did not release pointer capture");
  dispatch(Event::mouse_up(drop_x, drop_y));
  require(project.revision == revision, "Cancelling a widget drag changed the project");
  pump();
  dispatch(Event::mouse_down(945, 242));
  dispatch(Event::mouse_move(drop_x, drop_y));
  dispatch(Event::mouse_up(drop_x, drop_y));
  require(project.node(user_page, "btnSync").previous_sibling("widget") ==
              project.node(user_page, "btnEdit") && project.revision == revision + 1 &&
              project.state.selection.id == "btnSync",
          "Dropping a button after its sibling did not reorder it in XML");
  require(project.restore(true) && project.active().source == before_drag,
          "Widget reordering did not undo as one edit");
  app.repaint();
  pump();

  const auto search_target = canvas_text("搜索姓名、部门或工号");
  const float search_x = search_target.x + search_target.size / 2;
  const float search_y = search_target.y + search_target.size / 2;
  dispatch(Event::mouse_down(945, 242));
  dispatch(Event::mouse_move(search_x, search_y));
  dispatch(Event::mouse_up(search_x, search_y));
  require(project.node(user_page, "btnSync").parent() == project.node(user_page, "leftFilters") &&
              project.active().source.find("sender=\"btnSync\"") != std::string::npos,
          "Dragging to another layout lost the control or its signal");
  require(project.restore(true) && project.active().source == before_drag &&
              !project.can_move_widget({user_page, "filterBar"}, {user_page, "leftFilters"},
                                       WidgetDrop::Inside),
          "The move failed to undo or allowed a recursive layout");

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
  auto *source_viewport = box.get_by_id("source-editor");
  auto *source_editor = source_viewport->widget_as<ned::EditorWidget>();
  require(source_editor && source_editor->document() &&
              source_editor->document()->state.languageId == "xml",
          "Source pane did not mount the NED XML editor");
  const auto require_highlight = [&](ThemeSlot slot, const char *message) {
    const auto deadline = Clock::now() + 3s;
    do {
      const auto &document = *source_editor->document();
      for (int row = 0; row < document.state.lineCount(); ++row) {
        const auto &spans = document.highlight.spansForLine(row);
        if (std::any_of(spans.begin(), spans.end(), [&](const ColorSpan &span) {
              return span.slot == slot;
            }))
          return;
      }
      pump();
      std::this_thread::sleep_for(5ms);
    } while (Clock::now() < deadline);
    throw std::runtime_error(message);
  };
  require_highlight(ThemeSlot::Property, "NED did not highlight XML attributes");
  require(std::abs(source_viewport->width() - area.w) < 0.1f &&
              std::abs(source_viewport->height() - area.h) < 0.1f,
          "Source viewport exceeds its panel");
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, -1, 0));
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, 0, -1));
  pump();
  require(source_editor->document()->scroll_x > 0 && source_editor->document()->scroll_y > 0,
          "NED could not scroll the source in both directions");
  const auto ctrl = static_cast<int>(KeyMod::Control);
  box.set_focus(source_viewport);
  dispatch(Event::key_down(KeyCode::Home, ctrl));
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
      stun::graphics::TextMetrics metrics;
      require(box.measure_text(text, style.font_family, style.font_size, false, metrics),
              "Code font could not be measured");
      return metrics.width;
    };
    const float column = style.font_size * 0.5f;
    for (const auto *text : {"iiii", "WWWW", "    ", "中文"}) {
      require(std::abs(measure(text) - 4 * column) < 0.01f, "Code font broke column alignment");
    }

    if (source)
      continue;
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
  {
    Project validation(project.snapshot());
    validation.select(user_page, "actRefresh");
    const auto before = validation.active().source;
    require(!validation.property("id", "btnSync") && validation.active().source == before,
            "Inspector admitted a duplicate ID");
    require(validation.property("id", "actReload") &&
                prop(validation.node(user_page, "btnSync"), "action") == "actReload",
            "Action rename left a dangling reference");
    require(validation.remove() && prop(validation.node(user_page, "btnSync"), "action").empty(),
            "Action deletion left a dangling reference");
    validation.select(user_page, "btnSync");
    require(validation.duplicate() &&
                validation.root(user_page).child("connections")
                    .find_child_by_attribute("connection", "sender", validation.state.selection.id.c_str()),
            "Duplicate lost its outgoing connection");
    require(!validation.property("action", "missingAction") &&
                prop(validation.node(user_page, validation.state.selection.id), "action").empty(),
            "Inspector committed an unresolved action");
  }
  fill(CodePane, "<ui>" + std::string(300, 'x') + "\niW \t中", true);
  require(!project.active().error.empty(), "Malformed XML did not show a diagnostic");
  require(static_cast<bool>(project.node(user_page, "btnSync")),
          "Invalid XML lost the last valid canvas");
  dispatch(Event::key_down(KeyCode::Home, ctrl));
  dispatch(Event::key_down(KeyCode::End));
  require(source_editor->document()->scroll_x > 0, "NED did not reveal the edited long line");
  dispatch(Event::key_down(KeyCode::End, ctrl));
  dispatch(Event::key_down(KeyCode::Home));
  const auto caret_x = [&] {
    float x = 0, y = 0, w = 0, h = 0;
    source_editor->get_caret_rect(*source_viewport, x, y, w, h);
    require(h == project.state.fonts.editor_line_height(), "NED did not adopt the source line height");
    return x;
  };
  const float start = caret_x();
  for (int column : {1, 2, 3, 4, 6}) {
    dispatch(Event::key_down(KeyCode::Right));
    require(std::abs(caret_x() - start - column * project.state.fonts.editor * 0.5f) < 0.01f,
            "NED caret drifted from the code font columns");
  }
  dispatch(Event::key_down(KeyCode::Z, ctrl));
  pump();
  require(project.active().source == valid && project.active().error.empty(),
          "NED undo did not restore valid XML and clear the diagnostic");

  project.state.code = WorkbenchState::Code::Types;
  pump();
  const auto generated = source_editor->text();
  require(!generated.empty() && source_editor->document()->read_only &&
              source_editor->document()->state.languageId == "toad",
          "Generated types did not open as read-only ToadScript");
  dispatch(Event::text_input("not persisted"));
  pump();
  require(source_editor->text() == generated, "NED allowed editing generated declarations");

  project.state.code = WorkbenchState::Code::Controller;
  pump();
  const auto controller = project.controller();
  require(source_editor->text() == controller && !source_editor->document()->read_only &&
              source_editor->document()->state.languageId == "toad",
          "Controller did not open as editable ToadScript");
  const auto edited_controller = controller + "\n// Edited in NED\n";
  fill(CodePane, edited_controller, true);
  require(project.controller() == edited_controller, "NED did not sync the controller edit");
  require_highlight(ThemeSlot::Comment, "NED did not highlight the ToadScript controller");
  dispatch(Event::key_down(KeyCode::S, ctrl));
  {
    std::ifstream file(project_path);
    Project saved(Json::parse(file));
    require(saved.controller() == edited_controller, "Ctrl+S did not save the controller");
  }
  dispatch(Event::key_down(KeyCode::Z, ctrl));
  pump();
  require(project.controller() == controller, "NED undo did not restore the controller");
  project.state.code = WorkbenchState::Code::Xml;
  pump();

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
  project.edit_controller(R"(
    function handlePressed(event) {
      return map {mutations: list(map {type: "set_text", target: event.target, text: "连接已执行"})};
    };
    export("handlePressed");
  )");
  require(!project.connect("imaginarySignal", "missingReceiver", "unknown()") &&
              !project.connect("onClick", "$controller", "unknown()") &&
              project.connect("onClick", "$controller", "handlePressed()"),
          "Signal connection not added");
  require(project.controller().find("function handlePressed") != std::string::npos &&
              project.types().find("btnRefresh: Native.Button") != std::string::npos,
          "Generated scaffolds do not reflect XML edits");
  {
    pugi::xml_document authored;
    require(static_cast<bool>(authored.load_string(project.active().source.c_str())),
            "Could not load the ToadStudio test document");
    auto root = first_widget(authored.document_element());
    auto button = root.append_child("button");
    button.append_attribute("id") = "htmlButton";
    button.text() = "Native XML button";
    auto select = root.append_child("select");
    select.append_attribute("id") = "htmlSelect";
    auto option = select.append_child("option");
    option.append_attribute("value") = "html";
    option.append_attribute("selected") = "selected";
    option.text() = "Native option";
    std::ostringstream source;
    authored.save(source);
    require(project.edit_source(source.str()) && visual_widget(project.node(user_page, "htmlButton")),
            "The designer did not admit an HTML-style button");
    project.select(user_page, "htmlButton");
    require(project.property("text", "Edited in designer") &&
                project.active().source.find("<button id=\"htmlButton\">Edited in designer</button>") !=
                    std::string::npos,
            "Editing a native button changed its XML shape");
    project.select(user_page, "btnRefresh");
  }
  app.view.synchronize_selection();
  app.repaint();
  pump();

  box.set_focus(source_viewport);
  dispatch(Event::key_down(KeyCode::F9));
  pump();
  require(project.state.live && app.preview_box(), "Native FlexUI preview did not open");
  const auto runtime_box = [&]() -> Box & {
    if (auto *runtime = app.preview_box()) return *runtime;
    throw std::runtime_error("FlexUI preview closed during the test: " + project.state.notice);
  };
  const auto *native_button = runtime_box().get_by_id("htmlButton");
  require(native_button && native_button->tag() == "button" &&
              native_button->text() == "Edited in designer",
          "The preview lost the native XML button");
  const auto *native_select = runtime_box().get_by_id("htmlSelect");
  const auto *select_widget = native_select ? native_select->widget_as<SelectWidget>() : nullptr;
  require(select_widget && select_widget->selected_value() == "html",
          "The preview lost the native select option value");
  const auto preview_font = [&](const char *id) {
    const auto *element = runtime_box().get_by_id(id);
    require(element && element->computed_style &&
                element->computed_style->font_family == "studio-cjk",
            "Preview widget did not inherit the bundled CJK font");
    const auto &style = *element->computed_style;
    stun::graphics::TextMetrics metrics;
    require(runtime_box().measure_text("编辑用户", style.font_family, 24,
                                      style.font_weight >= FontWeight::Bold, metrics) &&
                std::abs(metrics.width - 96.0f) < 1.0f && metrics.height > 0,
            "Preview renderer did not measure the bundled CJK glyphs");
  };
  const auto preview_click = [&](const char *id) {
    auto &runtime = runtime_box();
    auto *element = runtime.get_by_id(id);
    require(element && element->width() > 0 && element->height() > 0, "Preview widget did not mount");
    const auto x = element->absolute_x() + element->width() / 2;
    const auto y = element->absolute_y() + element->height() / 2;
    auto down = Event::mouse_down(x, y), up = Event::mouse_up(x, y);
    runtime.dispatch_event(down);
    runtime.dispatch_event(up);
    pump();
  };
  preview_font("btnRefresh");
  preview_font("searchInput");
  preview_font("userTable");
  preview_click("btnRefresh");
  require(runtime_box().get_by_id("btnRefresh")->text() == "连接已执行",
          "Authored Toad slot did not run on the renamed native button");
  auto *search = runtime_box().get_by_id("searchInput");
  auto *table = runtime_box().get_by_id("userTable");
  require(search && table, "Native data entry and table did not mount");
  runtime_box().set_focus(search);
  auto search_text = Event::text_input(project.users.front().id);
  runtime_box().dispatch_event(search_text);
  require(table->attribute("data-row-count") && *table->attribute("data-row-count") == "1" &&
              table->attribute("data-column-count") && *table->attribute("data-column-count") == "5",
          "Authored onChange connection did not filter the native table");
  preview_click("btnEdit");
  auto *role = runtime_box().get_by_id("inpEditRole");
  require(role && role->widget_as<InputWidget>(), "Preview route did not open the employee form");
  preview_font("inpEditRole");
  preview_font("btnModalSave");
  role->widget_as<InputWidget>()->set_text_value("资深架构师");
  preview_click("btnModalSave");
  require(runtime_box().get_by_id("btnRefresh") &&
              project.users.front().role == "资深架构师",
          "Native modal slot did not commit and return to the calling page");
  require(app.save(true), "Project could not be saved");
  std::ifstream project_file(project_path);
  Project reopened(Json::parse(project_file));
  require(reopened.active().source == project.active().source &&
              reopened.controller() == project.controller() &&
              reopened.users.front().role == project.users.front().role,
          "Reopening a project lost XML, controller source or edited data");
  require(!reopened.edit_source("<ui>"), "Invalid XML was accepted");
  Project recovered(reopened.snapshot());
  require(recovered.active().source == "<ui>" && !recovered.active().error.empty() &&
              static_cast<bool>(recovered.node(user_page, "btnRefresh")),
          "The saved draft or last valid designer tree was lost");
  project.toggle_live();
  pump();
  project.select("LoginWindow.ui.xml");
  project.toggle_live();
  pump();
  preview_click("btnLoginSubmit");
  require(runtime_box().get_by_id("contentHost__userTable") &&
              runtime_box().get_by_id("btnShellLogout"),
          "Project routing or the default Viewport page was not mounted");
  preview_click("btnShellLogout");
  require(runtime_box().get_by_id("btnLoginSubmit"),
          "The referenced logout Action did not return to the login page");

  project.toggle_live();
  pump();
  auto chart_item = Json{};
  for (const auto& group : project.palette)
    for (const auto& item : group.at("items"))
      if (item.value("kind", "") == "Chart") chart_item = item;
  require(!chart_item.empty() && project.insert(chart_item, project.state.selection),
          "RAD chart palette item could not be inserted");
  const auto chart_id = project.state.selection.id;
  project.edit_controller(project.controller() + R"(
    function handleChart(event) {
      if (!event.item_present || event.series_id != "Retail" || event.item_value != 35) {
        throw "Unexpected chart selection";
      };
      return map {mutations: list(map {type: "set_attribute", target: event.target,
                                      name: "data-chart-selection", value: event.item_id})};
    };
    export("handleChart");
  )");
  require(project.connect("onSelect(point)", "$controller", "handleChart()"),
          "RAD chart selection signal could not be linked to Toad");
  project.toggle_live();
  pump();
  auto& chart_box = runtime_box();
  auto* chart = chart_box.get_by_id(chart_id);
  require(chart && chart->widget, "RAD chart did not mount in the native preview");
  std::optional<Event> january;
  for (float y = 1; y < chart->height() && !january; y += 3) {
    for (float x = 1; x < chart->width(); x += 3) {
      auto mouse = Event::mouse_up(chart->absolute_x() + x, chart->absolute_y() + y);
      const auto item = chart->widget->activated_item(*chart, mouse);
      if (item && item->id == "jan") {
        january = mouse;
        break;
      }
    }
  }
  require(january.has_value(), "RAD chart did not render the authored bar");
  auto down = Event::mouse_down(january->x, january->y);
  chart_box.dispatch_event(down);
  chart_box.dispatch_event(*january);
  const auto* selected = chart->attribute("data-chart-selection");
  require(selected && *selected == "jan", "RAD chart selection did not run the authored Toad slot");
  std::cout << "ToadStudio native XML round trip, components, styles, bindings, signals and "
               "runtime preview passed\n";
}

} // namespace
} // namespace toadstudio

int main(int argc, char **argv) {
  using namespace toadstudio;
  using namespace flexUI;
  try {
    bool smoke = false, start_preview = false;
    fs::path project_path;
    for (int i = 1; i < argc; ++i) {
      const std::string_view argument = argv[i];
      if (argument == "--smoke") smoke = true;
      else if (argument == "--live") start_preview = true;
      else if (argument == "--project" && i + 1 < argc) project_path = fs::u8path(argv[++i]);
      else throw std::runtime_error("Usage: flexui_toadstudio [--project FILE] [--live]");
    }
    const auto asset = fs::absolute(argv[0]).parent_path() / "toadstudio-project.json";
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
    SmokeSettingsFile smoke_project{smoke ? fs::path(smoke_settings.path.string() + ".project")
                                          : fs::path{}};
    if (smoke) project_path = smoke_project.path;
    else if (project_path.empty()) {
      project_path = preferences.empty() ? fs::current_path() / "toadstudio-workspace.json"
                                        : preferences.parent_path() / "project.json";
    }
    std::ifstream stream(fs::exists(project_path) ? project_path : asset);
    if (!stream) throw std::runtime_error("Could not open the saved project or project template");
    Project project(Json::parse(stream));
    if (!smoke && !preferences.empty())
      project.state.fonts = load_font_settings(preferences);
    if (start_preview)
      project.toggle_live();
    App *app = nullptr;
    auto registry = WidgetRegistry::builtins();
    if (const auto ned_error = ned::register_editor_widget(registry))
      throw std::runtime_error(ned_error.message);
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
        else if (!app->view.pointer_gesture_active())
          widget.release_pointer_capture();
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
    config.frame_mode = GCanvasWindowHostFrameMode::Continuous;
    auto built = GCanvasWindowHost::create(config, std::move(builder));
    if (!built)
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    auto &box = built.host->application().box();
    fonts(box, asset.parent_path());
    if (!ned::register_editor_font(box, asset.parent_path() / "toadstudio-code-sc.otf"))
      throw std::runtime_error("Could not register the NED editor font");
    App editor(box, project, preferences, project_path, asset.parent_path(), !smoke);
    struct ClearApp {
      App *&active;
      ~ClearApp() { active = nullptr; }
    } clear_app{app};
    app = &editor;
    box.set_event_callback([&](Element &element, const Event &event) {
      if (app)
        app->field_event(element, event);
    });
    if (smoke) {
      verify(*built.host, editor, project, preferences, project_path);
      app = nullptr;
      require(static_cast<bool>(built.host->request_close()), "Workbench close failed");
      require(static_cast<bool>(built.host->pump_once(0)), "Workbench shutdown failed");
      return 0;
    }
    const auto ran = built.host->run({
        [&](Clock::time_point now, double) { editor.frame(now); },
        [&] { editor.layout_fields(); },
    });
    if (!ran)
      throw std::runtime_error(ran.error.message);
    editor.consume_edits();
    if (!editor.save()) throw std::runtime_error("Could not save the project on close");
    app = nullptr;
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "ToadStudio: " << error.what() << '\n';
    return 1;
  }
}
