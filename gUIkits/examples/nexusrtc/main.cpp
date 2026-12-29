#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gUIkits/components/registry.h>
#include <windows.h>
#undef interface
#endif
#include "../host_media_bridge.h"
#include "conference.h"
#include "view.h"

#include <gUIkits/core/element.h>
#include <gUIkits/gcanvas_window_host.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/text_util.h>
#include <gUIkits/components/input_widget.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace nexusrtc {
namespace {

using namespace gUIkits;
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

gUIkits::StyleLayerSpec styles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("app")}).apply("w-full h-full relative overflow-hidden").set("font-family", "sans-serif");
  layer.rule({id("app"), tag("input")}).set({
      {"background-color", "#00000000"},
      {"border-color", "#00000000"},
      {"border-width", "0px"},
      {"padding-left", "2px"},
      {"padding-right", "2px"},
      {"color", "#f2f7ffff"},
  });
  layer.rule({id("app"), tag("input").state("hover")}).set("background-color", "#00000000");
  layer.rule({id("app"), tag("input").state("focus")}).set("border-color", "#33d499ff");
  layer.rule({id("app"), tag("input"), child_part("placeholder")}).set("color", "#94a3b8ff");
  layer.rule({id("conference")}).apply("absolute left-0 top-0 w-full h-full");
  layer.rule({cls("field")}).apply("absolute hidden z-[1] p-0 m-[0] text-[12px]").set({
      {"border", "none"},
      {"font-family", "sans-serif"},
  });
  layer.rule({classes({"field", "shown"})}).apply("flex left-[var(--field-x)] top-[var(--field-y)] w-[var(--field-w)] h-[var(--field-h)]");
  layer.rule({cls("field"), child_tag("placeholder")}).apply("text-[#94a3b8]");
  layer.rule({cls("field"), child_tag("text")}).apply("text-[#f1f5f9]");
  layer.rule({cls("field"), child_tag("caret")}).apply("bg-[#6ee7b7]");
  layer.rule({id("destination")}).set("font-family", "nexus-mono");
  layer.rule({id("destination"), child_tag("text")}).apply("text-[#6ee7b7]");
  return layer;
}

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
    fields_[id]->set_cursor_pos(gUIkits::utf8_scalar_count(value));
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
              gUIkits::graphics::TextMetrics metrics{};
              if (box_.measure_text(text, family, size, bold, metrics))
                return metrics.width;
              return size * .55f * gUIkits::utf8_scalar_count(text);
            }};
  }
};

} // namespace
} // namespace nexusrtc

int main(int argc, char **argv) {
  using namespace nexusrtc;
  using namespace gUIkits;
  try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool compact = mode == "--compact";
    Conference room;
    room.handset = mode == "--mobile";
    App *app = nullptr;
    auto registry = gUIkits::components::standard_registry();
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
    builder.widget_registry(std::move(registry)).xml_entry(xml).style_layer(styles_layer());
    GCanvasWindowHostConfig config;
    config.window.title = "NexusRTC — Global All-Hands";
    config.window.width = compact ? 384 : 1280;
    config.window.height = compact ? 790 : 820;
    config.window.visible = true;
    config.window.native_pixel_size = true;
    config.window.backend = gcanvas::Backend::Vulkan;
    config.frame_mode = GCanvasWindowHostFrameMode::Continuous;
    auto built = GCanvasWindowHost::create(config, std::move(builder));
    if (!built)
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    auto &box = built.host->application().box();
    register_fonts(box);
    guikits_examples::media::sync_environment(&box);
    App display(box, room);
    app = &display;
    box.set_event_callback([&](Element &element, const Event &event) {
      if (app)
        app->handle_field_event(element, event);
    });
    const auto ran = built.host->run({
        [&](Clock::time_point now, double) { display.advance(now); },
        [&] { display.layout_inputs(); },
    });
    if (!ran) throw std::runtime_error(ran.error.message);
    app = nullptr;
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "NexusRTC: " << error.what() << '\n';
    return 1;
  }
}
