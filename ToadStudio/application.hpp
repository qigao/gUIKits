#pragma once

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
  #undef interface
#endif

#include "project.h"
#include "workbench.h"
#include "preview.h"
#ifdef TOADSTUDIO_LUCID
#include <guikits/views/editor_widget.h>
namespace studio_editor = lucid;
#else
#include <ned_embed.h>
namespace studio_editor = ned;
#endif

#include <gUIkits/element.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/text_layout.h>
#include <gUIkits/text_util.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/select_widget.h>
#include <gUIkits/widgets/textarea_widget.h>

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
#include <utility>

namespace toadstudio {
namespace {

namespace fs = std::filesystem;
using namespace gUIkits;

constexpr std::array names{"tree-search",    "palette-search", "quick-search",
                           "rename",         "classes",        "property-name",
                           "property-value", "binding-name",   "binding-expression",
                           "signal-name",    "receiver",       "slot",
                           "widget-x",       "widget-y",
                           "widget-width",   "widget-height",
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
    <input id="widget-x" class="field" aria-label="Widget X in pixels"/>
    <input id="widget-y" class="field" aria-label="Widget Y in pixels"/>
    <input id="widget-width" class="field" aria-label="Widget width in pixels"/>
    <input id="widget-height" class="field" aria-label="Widget height in pixels"/>
    <input id="inline-text" class="field" aria-label="Edit component text"/>
)"
#ifdef TOADSTUDIO_LUCID
    R"(<text-editor )"
#else
    R"(<ned-editor )"
#endif
    R"(id="source-editor" class="field" focusable="true" aria-label="XML and Toad source"/>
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
.field > placeholder, .code > placeholder { color: #939aa4; }
.field > caret, .code > caret { background-color: #13e6b1; }
.code-viewport { overflow: auto; scrollbar-width: thin; flex-direction: column;
                 align-items: flex-start; }
.code { box-sizing: border-box; flex-shrink: 0; min-width: 100%; min-height: 100%;
        font-family: NedMono; padding: 6px 8px;
        font-size: var(--studio-raw-size, 14px); line-height: var(--studio-raw-line, 21px);
        tab-size: 2; --textarea-font-metrics: 1; }
#classes > text { color: #a3e9f6; }
#source-editor {
  font-family: NedMono;
  font-size: var(--studio-editor-size, 16px);
  line-height: var(--studio-editor-line, 25px);
  --ned-text: #f0f5ff;
  --ned-muted: #939aa4;
  --ned-accent: #13e6b1;
  --ned-selection: #2e4785;
  --ned-active-line: #181c20;
  --ned-gutter-bg: #111416;
  --ned-marked-line: #123b35;
  --ned-comment: #91a2bd;
  --ned-keyword: #cbb3ff;
  --ned-string: #a3e6ae;
  --ned-number: #f6bd89;
  --ned-function: #93c5fd;
  --ned-type: #67e8f9;
  --ned-property: #c8caff;
  --ned-constant: #f6bd89;
  --ned-operator: #b6c5e1;
  --ned-punctuation: #939aa4;
  --ned-special: #fdacd3;
}
#source-editor:focus-visible { outline: 1px solid #13e6b1; }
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

void register_bundled_font(Box &box, const char *family, const fs::path &path) {
  if (!fs::is_regular_file(path))
    throw std::runtime_error("Missing ToadStudio font: " + path.filename().string());
  if (!box.register_font(family, path.string()))
    throw std::runtime_error("Could not register ToadStudio font: " + path.filename().string());
}

void register_ui_fonts(Box &box, const fs::path &directory) {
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
  register_bundled_font(box, "studio-cjk", directory / "toadstudio-ui-sc.otf");
}

class App {
public:
  App(Box &box, Project &project, fs::path preferences, fs::path project_path,
      const fs::path &assets, bool visible_preview)
      : view(project, controls()), box_(box), project_(project),
        preferences_(std::move(preferences)), project_path_(std::move(project_path)),
        saved_revision_(project.revision), observed_revision_(project.revision),
        preview_(project, [assets](Box &preview_box) {
          register_ui_fonts(preview_box, assets);
          register_bundled_font(preview_box, "studio-code", assets / "toadstudio-code-sc.otf");
        }, visible_preview) {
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
        source_editor_ = element->widget_as<studio_editor::EditorWidget>();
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
      project_.state.notice = written ? "Project saved" : "Could not save project";
      repaint();
    }
    return written;
  }

  void frame(Clock::time_point now) {
    const bool dirty = consume_edits();
    sync_code();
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

  void after_frame(Clock::time_point now) {
    layout_fields();
    // Opening the preview creates a second graphics context and its font atlases.
    // Give the workbench a frame to lay out its input widgets before doing that work.
    if (std::exchange(first_frame_presented_, true) && update_preview(now))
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
        auto document = std::make_shared<studio_editor::Document>(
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
  bool first_frame_presented_ = false;
  Element *root_ = nullptr;
  Element *surface_ = nullptr;
  std::array<Element *, FieldCount> elements_{};
  std::array<TextValueWidget *, FieldCount> values_{};
  std::array<std::string, FieldCount> last_{}, placeholders_{};
  Field focus_ = FieldCount;
  studio_editor::EditorWidget *source_editor_ = nullptr;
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
    project_.state.notice = error.empty() ? "Preview closed" : error;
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
                         : size * .55f * gUIkits::utf8_scalar_count(text);
            },
            [this] { save(true); }};
  }
};

template<typename Run>
void with_application(const fs::path &asset, const fs::path &preferences,
                      const fs::path &project_path, bool start_preview, bool visible, Run run) {
  std::ifstream stream(fs::exists(project_path) ? project_path : asset);
  if (!stream) throw std::runtime_error("Could not open the saved project or project template");
  Project project(Json::parse(stream));
  if (!preferences.empty())
    project.state.fonts = load_font_settings(preferences);
  if (start_preview)
    project.toggle_live();
  App *app = nullptr;
  auto registry = WidgetRegistry::builtins();
  if (const auto ned_error = studio_editor::register_editor_widget(registry))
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
  std::string stylesheet(css);
#ifdef TOADSTUDIO_LUCID
  // Lucid renamed the widget's CSS variables and the registered font family.
  const auto replace = [&](std::string_view name, std::string_view replacement) {
    for (auto pos = stylesheet.find(name); pos != std::string::npos; pos = stylesheet.find(name))
      stylesheet.replace(pos, name.size(), replacement);
  };
  replace("--ned-", "--editor-");
  replace("NedMono", "LucidMono");
#endif
  builder.widget_registry(std::move(registry)).xml_entry(xml).stylesheet(stylesheet);
  GCanvasWindowHostConfig config;
  config.window.title = "ToadStudio";
  config.window.width = 1440;
  config.window.height = 980;
  config.window.native_pixel_size = true;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = GCanvasWindowHostFrameMode::Continuous;
  auto built = GCanvasWindowHost::create(config, std::move(builder));
  if (!built)
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                             " " + built.error.application_error.ui_error.message);
  auto &box = built.host->application().box();
  register_ui_fonts(box, asset.parent_path());
  if (!studio_editor::register_editor_font(box, asset.parent_path() / "toadstudio-code-sc.otf"))
    throw std::runtime_error("Could not register the NED editor font");
  App editor(box, project, preferences, project_path, asset.parent_path(), visible);
  struct ClearApp {
    App *&active;
    ~ClearApp() { active = nullptr; }
  } clear_app{app};
  app = &editor;
  box.set_event_callback([&](Element &element, const Event &event) {
    if (app)
      app->field_event(element, event);
  });
  run(*built.host, editor, project);
}

} // namespace
} // namespace toadstudio
