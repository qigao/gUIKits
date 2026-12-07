#include "chat.h"
#include "view.h"

#include <flexUI/element.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/text_util.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/textarea_widget.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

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
  font-family: sans-serif;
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
  explicit ComposerInput(const std::function<bool()> &send) : send_(send) {}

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
  const std::function<bool()> &send_;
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
#elif __APPLE__
  use("sans-serif", "/System/Library/Fonts/Helvetica.ttc");
  use(get_emoji_font_name(), "/System/Library/Fonts/Apple Color Emoji.ttc");
#else
  use("sans-serif", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
  use("sans-serif-bold", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
  use(get_emoji_font_name(), "/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf");
#endif
}

class HostView {
public:
  HostView(Chat &chat, Box &box) : view(chat, make_controls()), chat_(chat), box_(box) {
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
              flex::TextMetrics metrics{};
              return box_.measure_text(text, emoji ? get_emoji_font_name() : "sans-serif", size,
                                       bold && !emoji, metrics)
                         ? metrics.width
                         : size * .52f * text.size();
            }};
  }
};

void verify_demo(Chat &chat, HostView &ui, GCanvasWindowHost &host) {
  const auto check = [](bool pass, const char *context) {
    if (!pass)
      throw std::runtime_error(context);
  };
  const auto pump = [&] {
    check(static_cast<bool>(host.pump_once(0)), "FlexUI frame failed");
    ui.sync_fields();
    check(static_cast<bool>(host.pump_once(0)), "FlexUI input layout failed");
  };
  pump();
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w > 0,
        "Desktop chat and sidebar didn't mount");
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
  const auto search = ui.view.fields()[SearchChats];
  click(search.x + 6, search.y + 12);
  check(box.focused_element() == box.query_selector("#chat-search"),
        "Search did not take native focus");
  dispatch(Event::text_input("Elena"));
  check(box.focused_element()->widget_as<InputWidget>()->text() == "Elena",
        "Native search input failed");
  ui.encode_field(SearchChats, "");
  click(729, 22);
  check(chat.preview == Preview::Mobile && ui.view.fields()[Composer].w == 0,
        "Mobile mode didn't open its chat list");
  click(586, 320);
  check(chat.mobile_chat && ui.view.fields()[Composer].w > 0, "Mobile chat did not open");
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
  ui.invalidate();
  pump();
  check(ui.view.fields()[Question].w > 0 && ui.view.fields()[Composer].w == 0,
        "Poll dialog did not isolate its fields");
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
  click(704, 150);
  check(chat.popup == Popup::Call, "Voice call preview did not open");
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  check(chat.popup == Popup::None, "Voice call preview did not close");
  std::cout << "Telemoji native desktop, mobile, reply, edit, reactions, receipts, pins and polls "
               "passed\n";
}

} // namespace
} // namespace telemoji

int main(int argc, char **argv) {
  using namespace telemoji;
  using namespace flexUI;
  try {
    const std::string mode = argc > 1 ? argv[1] : "";
    const bool test = mode == "--smoke";
    const fs::path asset = fs::absolute(argv[0]).parent_path() / "telemoji-data.json";
    std::ifstream stream(asset);
    if (!stream)
      throw std::runtime_error("Missing " + asset.string());
    Chat chat(Json::parse(stream));
    if (mode == "--mobile" || mode == "--mobile-chat")
      chat.preview = Preview::Mobile;
    if (mode == "--mobile-chat")
      chat.mobile_chat = true;
    if (mode == "--dark")
      chat.dark = true;
    HostView *ui = nullptr;
    const std::function<bool()> send = [&] {
      if (!ui)
        return false;
      ui->view.send();
      ui->invalidate();
      return true;
    };
    auto registry = WidgetRegistry::builtins();
    auto surface = registry.register_widget("telemoji-view", [&](const UiNodeDefinition &) {
      NativeCanvasWidget::Callbacks callbacks;
      callbacks.paint = [&](const Element &element, RenderCommandList &commands) {
        if (ui)
          ui->view.paint(element.width(), element.height(), commands);
      };
      callbacks.input = [&](NativeCanvasWidget &widget, const Event &event, Element &) {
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
    const auto input = registry.register_widget("telemoji-composer", [&](const UiNodeDefinition &) {
      return std::make_unique<ComposerInput>(send);
    });
    if (input)
      throw std::runtime_error(input.message);

    DesktopApplicationBuilder builder;
    builder.widget_registry(std::move(registry)).xml_entry(xml).stylesheet(css);
    GCanvasWindowHostConfig config;
    config.window.title = "Telemoji";
    config.window.width = mode == "--compact" ? 408 : 1180;
    config.window.height = 780;
    config.window.visible = !test;
    config.window.native_pixel_size = true;
    config.window.backend = gcanvas::Backend::OpenGL;
    auto built = GCanvasWindowHost::create(config, std::move(builder));
    if (!built) {
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    }
    auto &box = built.host->application().box();
    register_fonts(box);
    HostView display(chat, box);
    ui = &display;
    box.set_event_callback([&](Element &element, const Event &event) {
      if (!ui || event.target != &element || !element.has_class("field") ||
          event.type != EventType::KeyDown)
        return;
      if (event.key == KeyCode::Escape && chat.popup != Popup::None) {
        chat.popup = Popup::None;
        ui->invalidate();
      }
      if (chat.popup == Popup::Poll &&
          (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter)) {
        ui->view.submit_poll();
        ui->invalidate();
      }
    });
    if (test) {
      verify_demo(chat, display, *built.host);
      ui = nullptr;
      const auto closed = built.host->request_close();
      if (!closed || !built.host->pump_once(0))
        throw std::runtime_error("FlexUI shutdown failed");
      return 0;
    }
    auto previous = Clock::now();
    while (built.host->application().state() != DesktopApplicationState::Shutdown) {
      const auto now = Clock::now();
      display.advance(now);
      const auto frame =
          built.host->pump_once(std::chrono::duration<double>(now - previous).count());
      if (!frame)
        throw std::runtime_error(frame.error.message);
      if (built.host->application().state() == DesktopApplicationState::Shutdown)
        break;
      display.sync_fields();
      previous = now;
      std::this_thread::sleep_for(16ms);
    }
    ui = nullptr;
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Telemoji: " << error.what() << '\n';
    return 1;
  }
}
