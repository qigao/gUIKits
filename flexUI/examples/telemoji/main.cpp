#include "app.h"
#include "view.h"

#include <flexUI/element.h>
#ifndef TELEMOJI_MOBILE
#include <flexUI/gcanvas_window_host.h>
#endif
#include <flexUI/text_util.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/textarea_widget.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace telemoji {
namespace {

using namespace flexUI;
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

constexpr auto css = R"(
#app {
  width: 100%; height: 100%; position: relative; overflow: hidden;
  font-family: sans-serif;
  --input-bg: 0,0,0,0;
  --input-bg-hover: 0,0,0,0;
  --input-border: 0,0,0,0;
  --input-border-focus: 0,0,0,0;
  --input-border-width: 0;
  --input-padding-x: 0;
  --input-placeholder: 0.56,0.63,0.73,1;
  --textarea-bg: 0,0,0,0;
  --textarea-border: 0,0,0,0;
  --textarea-placeholder: 0.56,0.63,0.73,1;
}
#view { position: absolute; left: 0; top: 0; width: 100%; height: 100%; }
.field {
  display: none;
  position: absolute;
  padding: 0;
  margin: 0;
  font-family: sans-serif, telemoji-cjk;
  font-size: 14px;
  border: none;
  color: #1d293d;
  z-index: 1;
}
.field.shown {
  display: flex;
  left: var(--field-x); top: var(--field-y);
  width: var(--field-w); height: var(--field-h);
}
.field.small { font-size: 12px; }
.field > placeholder { color: #90a1b9; }
.field > text { color: #1d293d; }
.field > caret { background-color: #1d293d; }
#app.dark .field > text { color: #f1f5f9; }
#app.dark .field > caret { background-color: #f1f5f9; }
#composer { padding-top: 6px; line-height: 20px; }
#composer > [part=placeholder] { color: #90a1b9; }
)";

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
    use(flexUI::get_emoji_font_name(), fonts / "seguiemj.ttf");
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
  const auto settings = Json::parse(input, nullptr, false);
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

  void invalidate() { canvas_->mark_paint_dirty(); }

  void sync_fields() {
    for (int i = 0; i < FieldCount; ++i) {
      const auto area = view.fields()[i];
      auto &element = *elements_[i];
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
    if (changed)
      invalidate();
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
                box_.clipboard_port().write_text(text);
                chat_.notify("Copied to clipboard", "📋");
              } catch (const std::exception &) {
                chat_.notify("Clipboard unavailable", "📋");
              }
            },
            [this](const std::string &text, float size, bool bold, bool emoji) {
              stun::graphics::TextMetrics metrics{};
              return box_.measure_text(text, emoji ? get_emoji_font_name() : "sans-serif", size,
                                       bold && !emoji, metrics)
                         ? metrics.width
                         : size * .52f * text.size();
            },
            [this] {
              if (!store_preferences(preferences_file_, chat_))
                chat_.notify("Could not save settings", "⚠️");
            }};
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
  auto registry = WidgetRegistry::builtins();
  auto surface = registry.register_widget("telemoji-view", [&ui](const UiNodeDefinition &) {
    NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [&ui](const Element &element, RenderCommandList &commands) {
      if (ui)
        ui->view.paint(element.width(), element.height(), commands);
    };
    callbacks.input = [&ui](NativeCanvasWidget &widget, const Event &event, Element &) {
      if (!ui)
        return false;
      const bool handled = ui->view.input(event);
      if (handled)
        ui->invalidate();
      if (event.type == EventType::TouchStart)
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
  builder.widget_registry(std::move(registry)).xml_entry(xml).stylesheet(css);
  return builder;
}

void bind_shortcuts(Box &box, Chat &chat, HostView &ui) {
  box.set_event_callback([&](Element &element, const Event &event) {
    if (event.target != &element || !element.has_class("field") || event.type != EventType::KeyDown)
      return;
    if (event.key == KeyCode::Escape && chat.popup != Popup::None) {
      chat.popup = Popup::None;
      ui.invalidate();
    }
    if (chat.popup == Popup::Poll &&
        (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter)) {
      ui.view.submit_poll();
      ui.invalidate();
    }
  });
}

#ifndef TELEMOJI_MOBILE
void verify_demo(Chat &chat, HostView &ui, GCanvasWindowHost &host) {
  const auto check = [](bool pass, const char *context) {
    if (!pass)
      throw std::runtime_error(context);
  };
  const auto pump = [&] {
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
    ui.sync_fields();
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
  };
  pump();
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w == 0,
        "The compact window did not start in the chat list");
  auto &box = host.application().box();
  const auto dispatch = [&](Event event) {
    check(static_cast<bool>(host.application().dispatch_event(event)), "FlexUI input failed");
  };
  const auto click = [&](float x, float y) {
    dispatch(Event::mouse_move(x, y));
    dispatch(Event::mouse_down(x, y));
    dispatch(Event::mouse_up(x, y));
    pump();
  };
  const auto check_layout = [&](float width, float height) {
    RenderCommandList commands(box.renderer_capabilities());
    ui.view.paint(width, height, commands);
    for (const auto &field : ui.view.fields()) {
      if (field.w > 0 && field.h > 0)
        check(field.x >= 0 && field.y >= 0 && field.right() <= width && field.bottom() <= height,
              "A visible field extends outside the viewport");
    }
  };
  const auto composer_text = [&] {
    return box.query_selector("#composer")->widget_as<ComposerInput>()->text();
  };
  click(285, 32);
  check(chat.popup == Popup::Settings && ui.view.fields()[SearchChats].w == 0,
        "The settings button did not open a separate screen");
  click(230, 234);
  click(180, 346);
  click(180, 410);
  check(chat.dark && !chat.preferences.large_emoji && !chat.preferences.demo_replies,
        "Settings did not apply changes immediately");
  box.set_focus(box.query_selector("#view"));
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  check(chat.popup == Popup::None && ui.view.fields()[SearchChats].w > 0,
        "Escape did not return to the chats screen");

  dispatch(Event::key_down(KeyCode::Tab));
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  check(chat.popup == Popup::Settings, "The settings button was unreachable by keyboard");
  dispatch(Event::key_down(KeyCode::Tab));
  dispatch(Event::key_down(KeyCode::Space));
  pump();
  check(!chat.dark, "The theme control did not respond to the keyboard");
  check_layout(1040, 350);
  check(chat.popup == Popup::Settings && ui.view.fields()[SearchChats].w == 0,
        "Opening settings over the split layout exposed background fields");
  ui.invalidate();
  pump();
  dispatch(Event::key_down(KeyCode::Escape));
  pump();

  Chat silent_demo(chat.data);
  silent_demo.preferences.demo_replies = false;
  const auto message_count = silent_demo.messages().size();
  silent_demo.send("A local test message");
  silent_demo.advance(Clock::now() + 3s);
  check(silent_demo.messages().size() == message_count + 1 && !silent_demo.typing(),
        "Turning off demo replies still produced an automatic response");

  chat.dark = false;
  chat.preferences = {};
  ui.invalidate();
  pump();
  const auto search = ui.view.fields()[SearchChats];
  click(search.x + 6, search.y + 12);
  check(box.focused_element() == box.query_selector("#chat-search"),
        "Search did not take native focus");
  dispatch(Event::text_input("Elena"));
  check(box.focused_element()->widget_as<InputWidget>()->text() == "Elena",
        "Native search input failed");
  ui.encode_field(SearchChats, "");
  pump();
  click(120, 199);
  check(chat.thread_open && ui.view.fields()[Composer].w > 0,
        "Choosing a chat did not open its conversation");

  ui.encode_field(Composer, "Draft for Elena");
  check_layout(768, 620);
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w > 0,
        "The split layout did not fit at its breakpoint");
  check_layout(767, 620);
  check(ui.view.fields()[SearchChats].w == 0 && ui.view.fields()[Composer].w > 0,
        "Narrowing the window did not preserve the open thread");
  check_layout(320, 568);
  check(chat.active == 0 && composer_text() == "Draft for Elena",
        "Resizing changed the conversation or draft");
  ui.invalidate();
  pump();
  click(24, 32);
  check(!chat.thread_open && ui.view.fields()[SearchChats].w > 0 &&
            ui.view.fields()[Composer].w == 0,
        "Back did not open the compact chat list");
  click(120, 269);
  check(chat.active == 1 && ui.view.fields()[Composer].w > 0 && composer_text().empty(),
        "Switching chats left the previous recipient's draft in the composer");
  click(24, 32);
  click(120, 199);
  check(chat.active == 0 && chat.thread_open && composer_text() == "Draft for Elena",
        "Returning to a conversation did not restore its draft");
  check_layout(1040, 700);
  check(ui.view.fields()[SearchChats].w > 0 && composer_text() == "Draft for Elena",
        "Widening the window did not restore the sidebar and keep the draft");
  ui.invalidate();
  pump();
  click(290, 32);
  click(204, 81);
  check(ui.view.fields()[SearchMessages].w > 0 &&
            box.focused_element() == box.query_selector("#message-search"),
        "Conversation search was unreachable in the narrow header");
  click(298, 82);
  check(ui.view.fields()[SearchMessages].w == 0, "Conversation search did not close");
  ui.encode_field(Composer, "");

  const auto initial = chat.messages().size();
  const auto original = value(chat.messages().back(), "id");
  chat.reply = original;
  const auto composer = ui.view.fields()[Composer];
  click(composer.x + 6, composer.y + 12);
  check(box.focused_element() == box.query_selector("#composer"),
        "Composer did not take native focus");
  dispatch(Event::text_input("Hello from native FlexUI 👋"));
  dispatch(Event::key_down(KeyCode::Enter, static_cast<int>(KeyMod::Shift)));
  dispatch(Event::text_input("Second line"));
  dispatch(Event::key_down(KeyCode::Enter));
  check(chat.messages().size() == initial + 1 && chat.messages().back().contains("replyTo"),
        "Reply was not sent");
  const auto sent = value(chat.messages().back(), "id");
  check(value(chat.messages().back(), "text") == "Hello from native FlexUI 👋\nSecond line",
        "Native UTF-8 input or Shift+Enter was lost");
  chat.react(sent, "🔥");
  check(chat.messages().back().at("reactions").size() == 1, "Reaction was not recorded");
  chat.pin(sent);
  check(value(chat.current(), "pinnedMessageId") == sent, "Message was not pinned");
  chat.edit = sent;
  ui.encode_field(Composer, "Edited message");
  ui.view.send();
  check(value(chat.messages().back(), "text") == "Edited message", "Message was not edited");
  chat.advance(Clock::now() + 1s);
  check(value(chat.messages().back(), "status") == "read", "Read receipt did not advance");
  chat.advance(Clock::now() + 2s);
  check(chat.typing(), "Typing indicator did not advance");
  chat.advance(Clock::now() + 3s);
  check(chat.messages().size() == initial + 2, "Simulated reply did not arrive");
  chat.erase(sent);
  check(value(chat.current(), "pinnedMessageId").empty(), "Deleted message remained pinned");
  chat.popup = Popup::Poll;
  chat.poll_options = 4;
  check_layout(568, 320);
  check(ui.view.fields()[Question].w > 0 && ui.view.fields()[Option4].h >= 22 &&
            ui.view.fields()[Composer].w == 0,
        "The poll form did not fit inside a short viewport");
  ui.invalidate();
  pump();
  const auto fill = [&](Field field, const char *text) {
    const auto area = ui.view.fields()[field];
    click(area.x + 8, area.y + 12);
    dispatch(Event::text_input(text));
  };
  fill(Question, "Which design?");
  fill(Option1, "A");
  fill(Option2, "B");
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  check(chat.popup == Popup::None &&
            value(chat.messages().back()["attachment"], "title") == "Which design?",
        "Poll was not submitted from its native form");
  const auto poll = value(chat.messages().back(), "id");
  chat.vote(poll, 1);
  check(chat.messages().back()["attachment"]["options"][1].value("votes", 0) == 1,
        "Vote was not counted");
  pump();
  click(290, 32);
  click(204, 117);
  check(chat.popup == Popup::Call, "Voice call preview did not open");
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  check(chat.popup == Popup::None, "Voice call preview did not close");
  std::cout << "Telemoji settings, responsive layouts, navigation, drafts, editor, and chat actions passed\n";
}

#endif

} // namespace

struct App::Impl {
  Impl(Json data, fs::path file) : chat(std::move(data)), preferences_file(std::move(file)) {
    load_preferences(preferences_file, chat);
  }
  Chat chat;
  fs::path preferences_file;
  HostView *ui = nullptr;
  std::unique_ptr<HostView> display;
};

App::App(Json data, fs::path preferences_file)
    : impl_(std::make_unique<Impl>(std::move(data), std::move(preferences_file))) {}
App::~App() = default;

DesktopApplicationBuilder App::builder() { return make_builder(impl_->ui); }

void App::attach(Box &box) {
  register_fonts(box);
  impl_->display = std::make_unique<HostView>(impl_->chat, box, impl_->preferences_file);
  impl_->ui = impl_->display.get();
  bind_shortcuts(box, impl_->chat, *impl_->ui);
}

void App::advance() { impl_->ui->advance(Clock::now()); }
void App::sync_fields() { impl_->ui->sync_fields(); }
int App::focused_field() const { return impl_->ui->focused_field(); }
std::string App::field_text(Field field) const { return impl_->ui->field_text(field); }
void App::edit_field(Field field, std::string text, int cursor) {
  impl_->ui->edit_field(field, std::move(text), cursor);
}

bool App::back() {
  auto &chat = impl_->chat;
  if (!chat.thread_open && chat.popup == Popup::None) return false;
  impl_->ui->view.input(Event::key_down(KeyCode::Escape));
  impl_->ui->invalidate();
  return true;
}

} // namespace telemoji

#ifndef TELEMOJI_MOBILE
int main(int argc, char **argv) {
  using namespace telemoji;
  using namespace flexUI;
  try {
    const std::string mode = argc > 1 ? argv[1] : "";
    const bool test = mode == "--smoke";
    const bool start_compact = test || mode == "--compact" || mode == "--mobile" || mode == "--mobile-chat";
    const fs::path asset = fs::absolute(argv[0]).parent_path() / "telemoji-data.json";
    std::ifstream stream(asset);
    if (!stream)
      throw std::runtime_error("Missing " + asset.string());
    Chat chat(Json::parse(stream));
    const auto preferences_file = test ? fs::path{} : desktop_preferences_file();
    load_preferences(preferences_file, chat);
    if (!start_compact || mode == "--mobile-chat")
      chat.select(chat.active);
    if (mode == "--dark")
      chat.dark = true;
    HostView *ui = nullptr;
    auto builder = make_builder(ui);
    GCanvasWindowHostConfig config;
    config.window.title = "Telemoji";
    config.window.width = test ? 320 : start_compact ? 408 : 1040;
    config.window.height = test ? 568 : 700;
    config.window.visible = !test;
    config.window.backend = gcanvas::Backend::OpenGL;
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
    if (test) {
      verify_demo(chat, display, *built.host);
      ui = nullptr;
      const auto closed = built.host->request_close();
      if (!closed || !built.host->pump_once(0))
        throw std::runtime_error("FlexUI shutdown failed");
      return 0;
    }
    const auto ran = built.host->run({
        [&](Clock::time_point now, double) { display.advance(now); },
        [&] { display.sync_fields(); },
    });
    if (!ran)
      throw std::runtime_error(ran.error.message);
    ui = nullptr;
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Telemoji: " << error.what() << '\n';
    return 1;
  }
}
#endif
