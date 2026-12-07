#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef interface
#endif
#include "../host_media_bridge.h"
#include "conference.h"
#include "view.h"

#include <flexUI/element.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/native_canvas_widget.h>
#include <flexUI/text_util.h>
#include <flexUI/widgets/input_widget.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace nexusrtc {
namespace {

using namespace flexUI;
namespace fs = std::filesystem;

constexpr std::array ids{"attendee-search", "guest-name", "destination", "room-message"};
constexpr std::array placeholders{"Search 36+ attendees, +phone, SIP...",
                                  "e.g. Field Engineer (Mobile)", "Phone number or SIP URI",
                                  "Message all attendees..."};

constexpr auto xml = R"(
<ui name="nexusrtc">
  <div id="app">
    <conference-view id="conference" tabindex="0" aria-label="NexusRTC conference"/>
    <input id="attendee-search" class="field" aria-label="Search attendees"/>
    <input id="guest-name" class="field" aria-label="Participant label"/>
    <input id="destination" class="field" aria-label="Phone number or SIP URI"/>
    <input id="room-message" class="field" aria-label="Message all attendees"/>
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
  --input-border-focus: 0.2,0.83,0.6,1;
  --input-border-width: 0;
  --input-padding-x: 2;
  --input-placeholder: .58,.64,.72,1;
  --input-text: .95,.97,1,1;
}
#conference { position: absolute; left: 0; top: 0; width: 100%; height: 100%; }
.field {
  position: absolute; display: none; z-index: 1;
  padding: 0; margin: 0; font-size: 12px; border: none; font-family: sans-serif;
}
.field.shown {
  display: flex;
  left: var(--field-x); top: var(--field-y);
  width: var(--field-w); height: var(--field-h);
}
.field > placeholder { color: #94a3b8; }
.field > text { color: #f1f5f9; }
.field > caret { background-color: #6ee7b7; }
#destination { font-family: nexus-mono; }
#destination > text { color: #6ee7b7; }
)";

void register_fonts(Box &box) {
  const auto load = [&](const char *alias, const fs::path &file) {
    if (fs::is_regular_file(file))
      box.register_font(alias, file.string());
  };
#ifdef _WIN32
  if (const auto *root = std::getenv("WINDIR")) {
    const auto fonts = fs::path(root) / "Fonts";
    load("sans-serif", fonts / "segoeui.ttf");
    load("sans-serif-bold", fonts / "segoeuib.ttf");
    load("nexus-mono", fonts / "consola.ttf");
    load("nexus-mono-bold", fonts / "consolab.ttf");
    load(get_emoji_font_name(), fonts / "seguiemj.ttf");
  }
#elif __APPLE__
  load("sans-serif", "/System/Library/Fonts/Helvetica.ttc");
  load("nexus-mono", "/System/Library/Fonts/Menlo.ttc");
  load(get_emoji_font_name(), "/System/Library/Fonts/Apple Color Emoji.ttc");
#else
  const fs::path fonts("/usr/share/fonts/truetype");
  load("sans-serif", fonts / "dejavu/DejaVuSans.ttf");
  load("sans-serif-bold", fonts / "dejavu/DejaVuSans-Bold.ttf");
  load("nexus-mono", fonts / "dejavu/DejaVuSansMono.ttf");
  load(get_emoji_font_name(), fonts / "noto/NotoColorEmoji.ttf");
#endif
}

class App {
public:
  App(Box &box, Conference &room) : view(room, make_controls()), box_(box), room_(room) {
    canvas_ = box_.query_selector("#conference");
    if (!canvas_)
      throw std::runtime_error("Conference surface did not mount");
    for (int i = 0; i < FieldCount; ++i) {
      auto *element = box_.query_selector("#" + std::string(ids[i]));
      if (!element)
        throw std::runtime_error("Conference input did not mount");
      elements_[i] = element;
      fields_[i] = element->widget_as<InputWidget>();
      if (!fields_[i])
        throw std::runtime_error("Conference input has the wrong widget type");
      fields_[i]->set_placeholder(placeholders[i]);
    }
    write(Destination, "+1 (415) 555-0188");
  }

  View view;

  void repaint() { canvas_->mark_paint_dirty(); }

  bool input(const Event &event) {
    const bool handled = view.input(event);
    if (handled)
      repaint();
    return handled;
  }

  void paint(const Element &element, RenderCommandList &commands) {
    view.paint(element.width(), element.height(), commands,
               box_.media_environment().prefers_reduced_motion);
  }

  void layout_inputs() {
    for (int i = 0; i < FieldCount; ++i) {
      auto &element = *elements_[i];
      const auto rect = view.fields()[i];
      if (rect.w <= 0 || rect.h <= 0) {
        if (box_.focused_element() == &element)
          box_.set_focus(canvas_);
        element.remove_class("shown");
        continue;
      }
      element.set_custom_property("--field-x", pixels(rect.x));
      element.set_custom_property("--field-y", pixels(rect.y));
      element.set_custom_property("--field-w", pixels(rect.w));
      element.set_custom_property("--field-h", pixels(rect.h));
      element.add_class("shown");
    }
  }

  void advance(Clock::time_point now) {
    const bool dialing = room_.pending.has_value();
    bool invalid = room_.tick(now);
    if (dialing && !room_.pending && room_.tab == Tab::People) {
      write(Guest, "");
      view.reset_roster_scroll();
    }
    for (int i = 0; i < FieldCount; ++i) {
      const auto &text = fields_[i]->text();
      if (text == last_[i])
        continue;
      last_[i] = text;
      if (i == Search)
        view.reset_roster_scroll();
      invalid = true;
    }
    if (room_.in_call && !box_.media_environment().prefers_reduced_motion &&
        now - last_motion_ >= 70ms) {
      last_motion_ = now;
      invalid = true;
    }
    if (invalid)
      repaint();
  }

  void handle_field_event(Element &element, const Event &event) {
    if (event.type != EventType::KeyDown || event.target != &element)
      return;
    if (event.key == KeyCode::Escape && element.has_class("field")) {
      input(event);
      return;
    }
    if (event.key != KeyCode::Enter && event.key != KeyCode::KeypadEnter)
      return;
    if (&element == elements_[Message])
      view.send_chat();
    else if (&element == elements_[Destination] || &element == elements_[Guest])
      view.dial();
    else
      return;
    repaint();
  }

private:
  Box &box_;
  Conference &room_;
  Element *canvas_ = nullptr;
  std::array<Element *, FieldCount> elements_{};
  std::array<InputWidget *, FieldCount> fields_{};
  std::array<std::string, FieldCount> last_{};
  Clock::time_point last_motion_{};

  static std::string pixels(float v) { return std::to_string(v) + "px"; }

  void write(Field id, std::string value) {
    fields_[id]->set_text(value);
    fields_[id]->set_cursor_pos(flexUI::utf8_scalar_count(value));
    repaint();
  }

  Controls make_controls() {
    return {[this](Field id) { return fields_[id]->text(); },
            [this](Field id, std::string value) { write(id, std::move(value)); },
            [this](std::string_view value, std::string feedback) {
              try {
                box_.clipboard_port().write_text(value);
                room_.notify(std::move(feedback));
              } catch (const std::exception &) {
                room_.notify("Clipboard unavailable");
              }
            },
            [this](const std::string &text, const char *family, float size, bool bold) {
              flex::TextMetrics metrics{};
              if (box_.measure_text(text, family, size, bold, metrics))
                return metrics.width;
              return size * .55f * flexUI::utf8_scalar_count(text);
            }};
  }
};

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void test(GCanvasWindowHost &host, App &app, Conference &room, bool compact) {
  const auto pump = [&] {
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
    app.layout_inputs();
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
  };
  const auto event = [&](Event message) {
    require(static_cast<bool>(host.application().dispatch_event(message)), "Native input failed");
  };
  const auto click = [&](float x, float y) {
    event(Event::mouse_move(x, y));
    event(Event::mouse_down(x, y));
    event(Event::mouse_up(x, y));
    pump();
  };
  pump();
  require(room.people.size() == 8, "Default roster was not loaded");
  if (compact) {
    require(app.view.fields()[Search].w == 0, "Compact roster should start closed");
    click(279, 749);
    require(app.view.fields()[Search].w > 0, "Compact attendee drawer did not open");
    click(367, 114);
    require(app.view.fields()[Search].w == 0, "Compact drawer did not close");
    click(122, 66);
    require(room.dialog == Dialog::DialIn, "Compact dial-in dialog did not open");
    event(Event::key_down(KeyCode::Escape));
    pump();
    require(room.dialog == Dialog::None, "Escape did not close compact dial-in");
    std::cout << "NexusRTC compact layout, attendee drawer and dial-in passed\n";
    return;
  }

  const auto fill = [&](Field id, std::string text, bool replace = false) {
    const auto area = app.view.fields()[id];
    require(area.w > 0, "Expected input is hidden");
    click(area.x + 5, area.y + area.h / 2);
    if (replace)
      event(Event::key_down(KeyCode::A, static_cast<int>(KeyMod::Control)));
    event(Event::text_input(std::move(text)));
    pump();
  };
  click(718, 27);
  require(room.people.size() == 36 && room.gallery(false).pages == 3,
          "Large-room preset did not paginate");
  click(895, 80);
  require(room.gallery(false).page == 1 && room.gallery(false).paused > 0,
          "Next page or Last-N telemetry failed");
  fill(Search, "Elena");
  require(room.roster("Elena").size() == 1, "Search fixture did not match");
  auto *focused = host.application().box().focused_element();
  require(focused && focused->widget_as<InputWidget>()->text() == "Elena",
          "Roster search did not receive native input");
  click(909, 27);
  require(room.dialog == Dialog::DialIn && app.view.fields()[Search].w == 0,
          "Dial-in dialog did not isolate the background fields");
  event(Event::key_down(KeyCode::Escape));
  pump();
  require(room.dialog == Dialog::None, "Dial-in dialog did not close");
  click(1100, 83);
  require(room.tab == Tab::DialOut, "Dial Out tab did not open");
  fill(Guest, "Field Engineer");
  fill(Destination, "+1 (650) 555-0124", true);
  event(Event::key_down(KeyCode::Enter));
  pump();
  require(room.pending && room.pending->destination == "+1 (650) 555-0124",
          "Outbound call did not enter ringing");
  app.advance(Clock::now() + 2s);
  pump();
  require(!room.pending && room.people.size() == 37 && room.tab == Tab::People &&
              room.people.back().subtitle == "Field Engineer",
          "Simulated dial-out did not connect");
  click(1213, 83);
  require(room.tab == Tab::Chat, "Chat tab did not open");
  fill(Message, "Ready on the bridge.");
  event(Event::key_down(KeyCode::Enter));
  pump();
  require(room.chat.back().text == "Ready on the bridge.", "Room chat did not send on Enter");

  room.speaker = true;
  room.ribbon = true;
  require(room.gallery(false).spotlight && !room.gallery(false).audio.empty(),
          "Speaker layout and compact audio strip did not compose");
  room.sharing = true;
  require(room.gallery(false).share, "Presentation track did not enter the stage");
  room.low_data = true;
  require(room.gallery(false).subscribed == 0, "Low-data mode did not drop video subscriptions");
  room.mute_all();
  require(room.count(Filter::Unmuted) == 1, "Host moderation muted the wrong attendees");
  room.lower_hands();
  require(room.count(Filter::Hands) == 0, "Host moderation failed to lower all hands");
  room.set_in_call(false);
  require(!room.in_call && !room.pending && room.gallery(false).tiles.empty(),
          "Leave did not clear the stage");
  room.set_in_call(true);
  require(room.in_call && !room.gallery(false).tiles.empty(), "Rejoin did not restore the stage");
  std::cout
      << "NexusRTC gallery, Last-N, roster, dial-in, dial-out, chat, share and moderation passed\n";
}

} // namespace
} // namespace nexusrtc

int main(int argc, char **argv) {
  using namespace nexusrtc;
  using namespace flexUI;
  try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool compact = mode == "--compact" || mode == "--compact-smoke";
    const bool smoke = mode == "--smoke" || mode == "--compact-smoke";
    Conference room;
    room.handset = mode == "--mobile";
    App *app = nullptr;
    auto registry = WidgetRegistry::builtins();
    const auto error = registry.register_widget("conference-view", [&](const UiNodeDefinition &) {
      NativeCanvasWidget::Callbacks callbacks;
      callbacks.paint = [&](const Element &element, RenderCommandList &commands) {
        if (app)
          app->paint(element, commands);
      };
      callbacks.input = [&](NativeCanvasWidget &widget, const Event &event, Element &) {
        if (!app)
          return false;
        const bool handled = app->input(event);
        if (handled && (event.type == EventType::MouseDown || event.type == EventType::TouchStart))
          widget.request_pointer_capture();
        if (event.type == EventType::TouchEnd)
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
    config.window.title = "NexusRTC — Global All-Hands";
    config.window.width = compact ? 384 : 1280;
    config.window.height = compact ? 790 : 820;
    config.window.visible = !smoke;
    config.window.native_pixel_size = true;
    config.window.backend = gcanvas::Backend::Vulkan;
    auto built = GCanvasWindowHost::create(config, std::move(builder));
    if (!built)
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    auto &box = built.host->application().box();
    register_fonts(box);
    flexui_examples::media::sync_environment(&box);
    App display(box, room);
    app = &display;
    box.set_event_callback([&](Element &element, const Event &event) {
      if (app)
        app->handle_field_event(element, event);
    });
    if (smoke) {
      test(*built.host, display, room, compact);
      app = nullptr;
      require(static_cast<bool>(built.host->request_close()), "Window close request failed");
      require(static_cast<bool>(built.host->pump_once(0)), "Conference shutdown failed");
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
      display.layout_inputs();
      previous = now;
      std::this_thread::sleep_for(16ms);
    }
    app = nullptr;
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "NexusRTC: " << failure.what() << '\n';
    return 1;
  }
}
