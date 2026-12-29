#pragma once

#include <gUIkits/components/registry.h>
#include "app.h"
#include "view.h"

#include <gUIkits/core/element.h>
#ifndef TELEMOJI_MOBILE
#include <gUIkits/gcanvas_window_host.h>
#endif
#include <gUIkits/text_util.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/textarea_widget.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace telemoji {
namespace {

using namespace gUIkits;
namespace fs = std::filesystem;

constexpr std::array ids{"chat-search", "message-search", "composer", "emoji-search", "question",
                         "option-1",    "option-2",       "option-3", "option-4"};
constexpr std::array placeholders{"Search chats or messages...",
                                  "Filter messages in this chat...",
                                  "Message...",
                                  "Search emojis (fire, heart, party...)",
                                  "Ask a question... 🤔",
                                  "Option 1",
                                  "Option 2",
                                  "Option 3",
                                  "Option 4"};

constexpr auto xml = R"(
<ui name="telemoji">
  <div id="app">
    <telemoji-view id="view" tabindex="0" aria-label="Telemoji chat"/>
    <input id="chat-search" class="field" aria-label="Search chats or messages"/>
    <input id="message-search" class="field" aria-label="Filter messages in this chat"/>
    <telemoji-composer id="composer" class="field" tabindex="0" aria-label="Message"/>
    <input id="emoji-search" class="field small" aria-label="Search emojis"/>
    <input id="question" class="field" aria-label="Question"/>
    <input id="option-1" class="field" aria-label="Option 1"/>
    <input id="option-2" class="field" aria-label="Option 2"/>
    <input id="option-3" class="field" aria-label="Option 3"/>
    <input id="option-4" class="field" aria-label="Option 4"/>
  </div>
</ui>
)";

inline gUIkits::StyleLayerSpec styles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("app")}).apply("w-full h-full relative overflow-hidden").set("font-family", "sans-serif");
  layer.rule({id("app"), tag("input")}).set({
      {"background-color", "#00000000"},
      {"border-color", "#00000000"},
      {"border-width", "0px"},
      {"padding-left", "0px"},
      {"padding-right", "0px"},
  });
  layer.rule({id("app"), tag("input").state("hover")}).set("background-color", "#00000000");
  layer.rule({id("app"), tag("input").state("focus")}).set("border-color", "#00000000");
  layer.rule({id("app"), tag("input"), child_part("placeholder")}).set("color", "#8fa1baff");
  layer.rule({id("app"), tag("textarea")}).set({
      {"background-color", "#00000000"},
      {"border-color", "#00000000"},
  });
  layer.rule({id("app"), tag("textarea"), child_part("placeholder")}).set("color", "#8fa1baff");
  layer.rule({id("view")}).apply("absolute left-0 top-0 w-full h-full");
  layer.rule({cls("field")}).apply("hidden absolute p-0 m-[0] text-[#1d293d] z-[1]").set({
      {"font-family", "sans-serif, telemoji-cjk"},
      {"font-size", "14px"},
      {"border", "none"},
  });
  layer.rule({classes({"field", "shown"})}).apply("flex left-[var(--field-x)] top-[var(--field-y)] w-[var(--field-w)] h-[var(--field-h)]");
  layer.rule({classes({"field", "small"})}).apply("text-[12px]");
  layer.rule({cls("field"), child_tag("placeholder")}).apply("text-[#90a1b9]");
  layer.rule({cls("field"), child_tag("text")}).apply("text-[#1d293d]");
  layer.rule({cls("field"), child_tag("caret")}).apply("bg-[#1d293d]");
  layer.rule({id("app").cls("dark"), cls("field"), child_tag("text")}).apply("text-[#f1f5f9]");
  layer.rule({id("app").cls("dark"), cls("field"), child_tag("caret")}).apply("bg-[#f1f5f9]");
  layer.rule({id("composer")}).apply("pt-[6px] leading-[20px]");
  layer.rule({id("composer"), child_part("placeholder")}).apply("text-[#90a1b9]");
  return layer;
}

class ComposerInput : public TextAreaWidget {
public:
  explicit ComposerInput(std::function<bool()> send) : send_(std::move(send)) {}

  bool handle_event(const Event &event, Element &element) override {
    const bool enter = event.type == EventType::KeyDown &&
                       (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter);
    if (enter && (event.mods & static_cast<int>(KeyMod::Shift)) == 0 && !composing_) {
      return send_();
    }
    if (event.type == EventType::CompositionStart)
      composing_ = true;
    if (event.type == EventType::CompositionEnd || event.type == EventType::FocusOut)
      composing_ = false;
    return TextAreaWidget::handle_event(event, element);
  }

private:
  std::function<bool()> send_;
  bool composing_ = false;
};

void register_fonts(Box &box) {
  const auto use = [&](const std::string &alias, const fs::path &file) {
    if (fs::is_regular_file(file))
      box.register_font(alias, file.string());
  };
#ifdef _WIN32
  if (const char *root = std::getenv("WINDIR")) {
    const auto fonts = fs::path(root) / "Fonts";
    use("sans-serif", fonts / "segoeui.ttf");
    use("sans-serif-bold", fonts / "segoeuib.ttf");
    use(gUIkits::get_emoji_font_name(), fonts / "seguiemj.ttf");
  }
#elif defined(__ANDROID__)
  use("sans-serif", "/system/fonts/Roboto-Regular.ttf");
  use("sans-serif-bold", "/system/fonts/RobotoStatic-Regular.ttf");
  use("telemoji-cjk", "/system/fonts/NotoSansCJK-Regular.ttc");
#elif defined(__APPLE__) && !defined(TELEMOJI_MOBILE)
  use("sans-serif", "/System/Library/Fonts/Helvetica.ttc");
  use(get_emoji_font_name(), "/System/Library/Fonts/Apple Color Emoji.ttc");
#elif !defined(TELEMOJI_MOBILE)
  use("sans-serif", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
  use("sans-serif-bold", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
  use(get_emoji_font_name(), "/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf");
#endif
}

void load_preferences(const fs::path &file, Chat &chat) {
  if (file.empty())
    return;
  std::error_code error;
  if (fs::file_size(file, error) > 4096 || error)
    return;
  std::ifstream input(file, std::ios::binary);
  if (!input)
    return;
  const auto settings = [&]() {
    try { return Json::parse(input); }
    catch (const std::runtime_error&) { return Json{}; }
  }();
  if (!settings.is_object())
    return;
  const auto read = [&](const char *key, bool &target) {
    const auto item = settings.find(key);
    if (item != settings.end() && item->is_boolean())
      target = item->get<bool>();
  };
  read("dark", chat.dark);
  read("largeEmoji", chat.preferences.large_emoji);
  read("demoReplies", chat.preferences.demo_replies);
  const auto status = value(settings, "emojiStatus");
  const auto &statuses = chat.data.at("statuses");
  if (std::any_of(statuses.begin(), statuses.end(), [&](const Json &entry) {
        return value(entry, "emoji") == status;
      }))
    chat.status = status;
}

bool store_preferences(const fs::path &file, const Chat &chat) {
  if (file.empty())
    return true;
  fs::path directory;
  bool saved = false;
  try {
    fs::create_directories(file.parent_path());
    const auto stamp = Clock::now().time_since_epoch().count();
    const auto staging = file.parent_path() / (".telemoji-save-" + std::to_string(stamp));
    if (!fs::create_directory(staging))
      return false;
    directory = staging;
    const auto staged = directory / file.filename();
    std::ofstream output(staged, std::ios::binary);
    output << Json{{"dark", chat.dark}, {"largeEmoji", chat.preferences.large_emoji},
                   {"demoReplies", chat.preferences.demo_replies}, {"emojiStatus", chat.status}}
                  .dump(2)
           << '\n';
    output.close();
    if (output) {
      fs::rename(staged, file);
      saved = true;
    }
  } catch (const std::exception &) {
    // Preserve the previous settings file when staging or replacement fails.
  }
  if (!directory.empty()) {
    std::error_code ignored;
    fs::remove(directory / file.filename(), ignored);
    fs::remove(directory, ignored);
  }
  return saved;
}

#ifndef TELEMOJI_MOBILE
fs::path desktop_preferences_file() {
#ifdef _WIN32
  if (const auto *base = _wgetenv(L"LOCALAPPDATA"); base && *base)
    return fs::path(base) / "Telemoji" / "settings.json";
#elif __APPLE__
  if (const auto *home = std::getenv("HOME"); home && *home)
    return fs::path(home) / "Library" / "Application Support" / "Telemoji" / "settings.json";
#else
  if (const auto *base = std::getenv("XDG_CONFIG_HOME"); base && *base)
    return fs::path(base) / "telemoji" / "settings.json";
  if (const auto *home = std::getenv("HOME"); home && *home)
    return fs::path(home) / ".config" / "telemoji" / "settings.json";
#endif
  return {};
}
#endif

class HostView {
public:
  HostView(Chat &chat, Box &box, fs::path preferences_file)
      : view(chat, make_controls()), chat_(chat), box_(box),
        preferences_file_(std::move(preferences_file)) {
    canvas_ = box.query_selector("#view");
    if (!canvas_)
      throw std::runtime_error("Telemoji canvas didn't mount");
    for (int i = 0; i < FieldCount; ++i) {
      elements_[i] = box.query_selector("#" + std::string(ids[i]));
      if (!elements_[i])
        throw std::runtime_error("A Telemoji input didn't mount");
      if (i == Composer) {
        auto *area = elements_[i]->widget_as<ComposerInput>();
        area->set_placeholder(placeholders[i]);
        values_[i] = area;
      } else {
        auto *input = elements_[i]->widget_as<InputWidget>();
        input->set_placeholder(placeholders[i]);
        values_[i] = input;
      }
    }
    apply_theme();
  }

  View view;
  std::string pending_copy;

  void invalidate() {
    view.invalidate_content();
    canvas_->mark_paint_dirty();
  }

  bool input(const Event &event) {
    // During transitions input is consumed without changing page contents.
    if (chat_.pages.busy()) return true;
    if (!view.input(event)) return false;
    invalidate();
    return true;
  }

  bool advance_navigation(double seconds, bool reduced) {
    const float before = view.back_offset();
    const bool popped = view.advance_back(seconds, reduced);
    if (popped || before != view.back_offset()) {
      for (auto *field : elements_)
        field->set_presentation_offset(view.back_offset(), 0);
      canvas_->mark_paint_dirty();
    }
    return popped;
  }

  bool poll_has_next() const {
    const int field = focused_field();
    return chat_.popup == Popup::Poll && field >= Question && field < Question + chat_.poll_options;
  }

  bool poll_return() {
    if (!view.sheet_active() || chat_.popup != Popup::Poll || focused_field() < Question)
      return false;
    if (poll_has_next())
      view.focus_poll(static_cast<Field>(focused_field() + 1));
    else
      box_.set_focus(canvas_);
    invalidate();
    return true;
  }

  void sync_fields() {
    if (chat_.popup != Popup::Poll && pending_focus_ >= Question) pending_focus_ = FieldCount;
    for (int i = 0; i < FieldCount; ++i) {
      const auto area = view.fields()[i];
      auto &element = *elements_[i];
      element.set_presentation_offset(view.back_offset(), 0);
      if (area.w > 0 && area.h > 0) {
        element.set_custom_property("--field-x", px(area.x));
        element.set_custom_property("--field-y", px(area.y));
        element.set_custom_property("--field-w", px(area.w));
        element.set_custom_property("--field-h", px(area.h));
        element.add_class("shown");
      } else {
        element.remove_class("shown");
        if (box_.focused_element() == &element)
          box_.set_focus(canvas_);
      }
    }
    if (pending_focus_ != FieldCount && view.fields()[pending_focus_].w > 0) {
      box_.set_focus(elements_[pending_focus_]);
      pending_focus_ = FieldCount;
    }
    if (pending_focus_ == FieldCount && focused_field() >= Question)
      view.note_poll_focus(static_cast<Field>(focused_field()));
    if (dark_ != chat_.dark)
      apply_theme();
  }

  void apply_theme() {
    dark_ = chat_.dark;
    auto *root = box_.query_selector("#app");
    if (dark_)
      root->add_class("dark");
    else
      root->remove_class("dark");
  }

  void encode_field(Field i, std::string text) {
    values_[i]->set_text_value(text);
    if (i == Composer)
      elements_[i]->widget_as<ComposerInput>()->set_cursor_position(static_cast<int>(text.size()));
    invalidate();
  }

  int focused_field() const {
    for (int i = 0; i < FieldCount; ++i)
      if (elements_[i] == box_.focused_element()) return i;
    return -1;
  }

  std::string field_text(Field field) const { return values_[field]->text_value(); }

  void edit_field(Field field, std::string text, int cursor) {
    encode_field(field, std::move(text));
    if (auto *area = elements_[field]->widget_as<TextAreaWidget>())
      area->set_cursor_position(cursor);
    else if (auto *input = elements_[field]->widget_as<InputWidget>())
      input->set_cursor_pos(static_cast<std::size_t>(cursor));
  }

  void advance(Clock::time_point now) {
    const auto seconds =
        chat_.recording == Clock::time_point{}
            ? -1
            : std::chrono::duration_cast<std::chrono::seconds>(now - chat_.recording).count();
    bool changed = chat_.advance(now) || seconds != previous_second_;
    for (int i = 0; i < FieldCount; ++i) {
      const auto &value = values_[i]->text_value();
      if (value == field_text_[i])
        continue;
      field_text_[i] = value;
      if (i == SearchChats)
        chat_.list_scroll = 0;
      if (i == SearchMessages)
        chat_.scroll_from_bottom = 0;
      if (i == SearchEmoji)
        chat_.emoji_scroll = 0;
      changed = true;
    }
    if (changed) invalidate();
    previous_second_ = seconds;
  }

private:
  Chat &chat_;
  Box &box_;
  fs::path preferences_file_;
  Element *canvas_ = nullptr;
  std::array<Element *, FieldCount> elements_{};
  std::array<TextValueWidget *, FieldCount> values_{};
  std::array<std::string, FieldCount> field_text_{};

  Field pending_focus_ = FieldCount;
  bool dark_ = false;
  long long previous_second_ = -1;

  static std::string px(float x) { return std::to_string(x) + "px"; }

  Controls make_controls() {
    return {[this](Field i) { return values_[i]->text_value(); },
            [this](Field i, std::string value) { encode_field(i, std::move(value)); },
            [this](Field i) { pending_focus_ = i; },
            [this](std::string_view text) {
              try {
                if (view.mobile_interactions) pending_copy = std::string(text);
                else box_.clipboard_port().write_text(text);
                chat_.notify("Copied to clipboard", "📋");
              } catch (const std::exception &) {
                chat_.notify("Clipboard unavailable", "📋");
              }
            },
            [this](const std::string &text, float size, bool bold, bool emoji) {
              float width = 0;
              const auto family = emoji ? get_emoji_font_name() : "sans-serif";
              return box_.measure_text_width(text, family, size, bold && !emoji, width)
                         ? width
                         : size * .52f * text.size();
            },
            [this] {
              if (!store_preferences(preferences_file_, chat_))
                chat_.notify("Could not save settings", "⚠️");
            },
            [this] { invalidate(); }};
  }
};

DesktopApplicationBuilder make_builder(HostView *&ui) {
  const auto send = [&ui] {
    if (!ui)
      return false;
    ui->view.send();
    ui->invalidate();
    return true;
  };
  auto registry = gUIkits::components::standard_registry();
  auto surface = registry.register_widget("telemoji-view", [&ui](const UiNodeDefinition &) {
    NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [&ui](const Element &element, RenderCommandList &commands) {
      if (ui)
        ui->view.paint(element.width(), element.height(), commands);
    };
    callbacks.input = [&ui](NativeCanvasWidget &widget, const Event &event, Element &) {
      if (!ui)
        return false;
      const bool handled = ui->input(event);
      if (event.type == EventType::TouchStart ||
          (ui->view.mobile_interactions && event.type == EventType::MouseDown))
        widget.request_pointer_capture();
      if (event.type == EventType::TouchEnd)
        widget.release_pointer_capture();
      return handled;
    };
    return std::make_unique<NativeCanvasWidget>(std::move(callbacks));
  });
  if (surface)
    throw std::runtime_error(surface.message);
  const auto input = registry.register_widget("telemoji-composer", [send](const UiNodeDefinition &) {
    return std::make_unique<ComposerInput>(send);
  });
  if (input)
    throw std::runtime_error(input.message);

  DesktopApplicationBuilder builder;
  builder.widget_registry(std::move(registry)).xml_entry(xml).style_layer(styles_layer());
  return builder;
}

void bind_shortcuts(Box &box, Chat &chat, HostView &ui) {
  box.set_event_callback([&](Element &element, const Event &event) {
    if (event.target != &element || !element.has_class("field") || event.type != EventType::KeyDown)
      return;
    if (event.key == KeyCode::Escape && chat.popup != Popup::None) {
      ui.view.dismiss_popup();
      ui.invalidate();
    }
    if (chat.popup == Popup::Poll &&
        (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter)) {
      if (!ui.poll_return()) ui.view.submit_poll();
      ui.invalidate();
    }
  });
}

#ifndef TELEMOJI_MOBILE
template<typename Run>
void with_application(const fs::path &executable, const fs::path &preferences_file,
                      int width, int height, bool visible, bool open_chat,
                      bool dark, Run run) {
  const fs::path asset = fs::absolute(executable).parent_path() / "telemoji-data.json";
  std::ifstream stream(asset);
  if (!stream)
    throw std::runtime_error("Missing " + asset.string());
  Chat chat(Json::parse(stream));
  load_preferences(preferences_file, chat);
  if (open_chat)
    chat.select(chat.active);
  if (dark)
    chat.dark = true;
  HostView *ui = nullptr;
  auto builder = make_builder(ui);
  GCanvasWindowHostConfig config;
  config.window.title = "Telemoji";
  config.window.width = width;
  config.window.height = height;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = GCanvasWindowHostFrameMode::Continuous;
  auto built = GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                             " " + built.error.application_error.ui_error.message);
  }
  auto &box = built.host->application().box();
  register_fonts(box);
  HostView display(chat, box, preferences_file);
  ui = &display;
  bind_shortcuts(box, chat, display);
  run(*built.host, chat, display);
  ui = nullptr;
}
#endif

} // namespace
} // namespace telemoji
