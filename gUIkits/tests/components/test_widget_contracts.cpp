#include <gUIkits/core/presentation.h>
#include <gUIkits/motion/spring.h>
#include <tinytest.hpp>
#undef group
#include "../test_support.h"

#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/renderer.h>
#include <gUIkits/text_layout.h>
#include <gUIkits/text_util.h>
#include <gUIkits/textedit.h>
#include <gUIkits/core/widget.h>
#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/breadcrumb_widget.h>
#include <gUIkits/components/calendar_widget.h>
#include <gUIkits/components/divider_widget.h>
#include <gUIkits/components/tree_widget.h>
#include <gUIkits/components/avatar_widget.h>
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/components/toggle_group_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/card_widget.h>
#include <gUIkits/components/colorpicker_widget.h>
#include <gUIkits/components/pagination_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/stepper_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/mobile_widgets.h>
#include <gUIkits/components/modal_widget.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/components/picker_widgets.h>
#include <gUIkits/components/toast_widget.h>
#include <gUIkits/components/tooltip_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <graphics/renderer.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace gUIkits;

namespace {

Event ctrl_key(KeyCode key) {
  return Event::key_down(key, static_cast<int>(KeyMod::Control));
}

Event ctrl_shift_key(KeyCode key) {
  return Event::key_down(
      key, static_cast<int>(KeyMod::Control) | static_cast<int>(KeyMod::Shift));
}

void render_widget(Widget& widget, const Element& elem, Renderer& renderer) {
  RenderCommandList commands(
      renderer.capabilities(),
      gUIkits::graphics::make_translation(elem.absolute_x(), elem.absolute_y()));
  commands.save();
  commands.translate(elem.absolute_x(), elem.absolute_y());
  widget.emit_render_commands(elem, commands);
  commands.restore();
  commands.replay(renderer);
}

struct DrawRectCall {
  float x;
  float y;
  float w;
  float h;
};

struct TextCall {
  std::string text;
  float x;
  float y;
};

class RecordingRenderer final : public gUIkits::graphics::Renderer {
public:
  bool measure_text(const std::string& text, const std::string& family, float, bool,
                    gUIkits::graphics::TextMetrics& result) override {
    if (family != get_emoji_font_name() || !emoji_advance) return false;
    result = {emoji_advance * static_cast<float>(utf8_scalar_count(text)),20.0f};
    return true;
  }
  bool register_font(const std::string& family,
                     const std::string& path) override {
    registered_font = family + ":" + path;
    return true;
  }
  void unregister_font(const std::string& family) override {
    unregistered_font = family;
  }
  void begin_frame(float width, float height, float) override {
    viewport_ = {0.0f, 0.0f, width, height};
    rects.clear();
    texts.clear();
  }
  void end_frame() override {}
  void set_retained_mode(bool) override {}
  void save() override {}
  void restore() override {}
  void reset() override {}
  void set_transform(const gUIkits::graphics::Transform&) override {}
  void translate(float, float) override {}
  void rotate(float) override {}
  void scale(float, float) override {}
  void clip_rect(float, float, float, float) override {}
  void reset_clip() override {}
  void set_global_alpha(float) override {}
  void set_shadow(const gUIkits::graphics::Shadow&) override {}
  void clear_shadow() override {}
  void set_blur(const gUIkits::graphics::BlurFilter&) override {}
  void clear_blur() override {}
  void fill_path(const std::string&, const gUIkits::graphics::Paint&) override {}
  void stroke_path(const std::string&, const gUIkits::graphics::Paint&, float) override {}
  void draw_line(float, float, float, float, const gUIkits::graphics::Paint&, float) override {}
  void draw_rect(float x, float y, float w, float h, float, const gUIkits::graphics::Paint&,
                 const gUIkits::graphics::Paint&, float) override {
    rects.push_back({x, y, w, h});
  }
  void draw_circle(float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float) override {}
  void draw_ellipse(float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float) override {}
  void draw_text(const std::string& text, float x, float y, const std::string&, float, bool,
                 const gUIkits::graphics::Color&) override {
    texts.push_back({text, x, y});
  }
  void draw_image(const std::string&, float, float, float, float) override {}
  void draw_svg(const std::string&, float, float, float, float) override {}
  void draw_svg_data(const std::string&, float, float, float, float) override {}
  void clear(const gUIkits::graphics::Color&) override {}
  gUIkits::graphics::Bounds viewport() const override { return viewport_; }
  bool supports_retained_mode() const override { return false; }
  void remove_cached(gUIkits::graphics::PaintHandle) override {}
  gUIkits::graphics::PaintHandle push_rect(float, float, float, float, float, const gUIkits::graphics::Paint&,
                              const gUIkits::graphics::Paint&, float, const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_circle(float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                                const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_ellipse(float, float, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&,
                                 float, const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_polygon(int, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                                 const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_star(int, float, float, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  gUIkits::graphics::PaintHandle push_path(const std::string&, const gUIkits::graphics::Paint&, const gUIkits::graphics::Paint&, float,
                              const gUIkits::graphics::Transform&, float) override {
    return nullptr;
  }
  void update_transform(gUIkits::graphics::PaintHandle, const gUIkits::graphics::Transform&) override {}

  std::vector<DrawRectCall> rects;
  std::vector<TextCall> texts;
  std::string registered_font;
  std::string unregistered_font;
  float emoji_advance = 0;

private:
  gUIkits::graphics::Bounds viewport_{0.0f, 0.0f, 320.0f, 200.0f};
};

// Explicit test double, not a production fallback. A fixture owns it
// before the Box and destroys it after all widget borrows end.
struct TestClipboard {
  std::string text;
  bool fail_write = false;
  bool fail_read = false;
  static std::string read(void* context, std::size_t maximum) {
    auto& owner = *static_cast<TestClipboard*>(context);
    if (owner.fail_read) throw std::runtime_error("test native read failure");
    if (owner.text.size() > maximum) throw std::length_error("test clipboard bound");
    return owner.text;
  }
  static void write(void* context, std::string_view value, std::size_t) {
    auto& owner = *static_cast<TestClipboard*>(context);
    if (owner.fail_write) throw std::runtime_error("test native write failure");
    owner.text.assign(value);
  }
  BoxOptions options() {
    BoxOptions result;
    result.clipboard = {this, &read, &write};
    return result;
  }
};

template <typename WidgetT>
struct WidgetHarness {
  TestClipboard clipboard;
  Box box{nullptr, clipboard.options()};
  Element* root = nullptr;
  Element* elem = nullptr;
  WidgetT* widget = nullptr;

  template <typename... Args>
  WidgetHarness(const std::string& tag, const StyleLayerSpec& styles, Args&&... args) {
    root = box.create("div", "root");
    elem = box.create_widget<WidgetT>(tag, "subject", std::forward<Args>(args)...);
    widget = static_cast<WidgetT*>(elem->widget);
    root->append(elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);
    box.load_style_layer(styles);
    box.update();
    box.set_focus(elem);
  }
};

const StyleLayerSpec kInputCss = ([] {
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("root")}).set({{"width", "100%"}, {"height", "100%"}});
  layer.rule({id("subject")}).set({
      {"width", "240px"},
      {"height", "40px"},
      {"padding", "6px 8px"},
      {"font-size", "20px"},
  });
  return layer;
}());

const StyleLayerSpec kTextAreaCss = ([] {
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("root")}).set({{"width", "100%"}, {"height", "100%"}});
  layer.rule({id("subject")}).set({
      {"width", "240px"},
      {"height", "120px"},
      {"padding", "6px 8px"},
      {"font-size", "20px"},
  });
  return layer;
}());

float textarea_expected_width(const Element& elem, const std::string& text) {
  const auto* style = &elem.computed_style();

  const auto metrics = resolve_editable_text_metrics(
      style, style->font_size, style->text_color,
      Color{0.63f, 0.63f, 0.63f, 1.0f}, 1.5f);

  ComputedStyle measure_style = *style;
  measure_style.font_family = metrics.font_family;
  measure_style.font_size = metrics.font_size;
  measure_style.text_transform = TextTransform::None;
  measure_style.word_spacing = 0.0f;

  float width = 0.0f;
  bool has_previous_glyph = false;
  size_t byte_pos = 0;
  while (byte_pos < text.size()) {
    const size_t start = byte_pos;
    const uint32_t cp = utf8_next_scalar(text, byte_pos).value;
    if (has_previous_glyph) {
      width += std::max(style->letter_spacing, 0.0f);
    }
    if (has_emoji(text.substr(start, byte_pos - start))) {
      width += metrics.font_size;
    } else {
      width += approximate_text_width(
          &measure_style, text.substr(start, byte_pos - start));
    }
    if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\f') {
      width += std::max(style->word_spacing, 0.0f);
    }
    has_previous_glyph = true;
  }

  return width;
}

float input_expected_width(const Element& elem, const std::string& text) {
  const auto* style = &elem.computed_style();

  const auto metrics = resolve_editable_text_metrics(
      style, style->font_size, style->text_color,
      Color{0.63f, 0.63f, 0.63f, 1.0f}, 1.0f);

  ComputedStyle measure_style = *style;
  measure_style.font_family = metrics.font_family;
  measure_style.font_size = metrics.font_size;
  measure_style.text_transform = TextTransform::None;
  measure_style.word_spacing = 0.0f;

  float width = 0.0f;
  bool has_previous_glyph = false;
  size_t byte_pos = 0;
  while (byte_pos < text.size()) {
    const size_t start = byte_pos;
    const uint32_t cp = utf8_next_scalar(text, byte_pos).value;
    if (has_previous_glyph) {
      width += std::max(style->letter_spacing, 0.0f);
    }
    if (has_emoji(text.substr(start, byte_pos - start))) {
      width += metrics.font_size;
    } else {
      width += approximate_text_width(
          &measure_style, text.substr(start, byte_pos - start));
    }
    if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\f') {
      width += std::max(style->word_spacing, 0.0f);
    }
    has_previous_glyph = true;
  }

  return width;
}

template <typename WidgetT>
void require_clipboard_roundtrip_contract(WidgetT& widget, Element& elem,
                                          const std::string& original) {
  check(widget.handle_event(Event::text_input(original), elem));
  check(widget.handle_event(ctrl_key(KeyCode::A), elem));

  check(widget.handle_event(ctrl_key(KeyCode::C), elem));
  check(widget.text() == original);

  check(widget.handle_event(ctrl_key(KeyCode::X), elem));
  check(widget.text().empty());

  check(widget.handle_event(ctrl_key(KeyCode::V), elem));
  check(widget.text() == original);
}

template <typename WidgetT>
void require_composition_contract(WidgetT& widget, Element& elem) {
  check(widget.handle_event(Event::text_input("ab"), elem));
  const std::string committed = widget.text();

  auto start = Event::composition_start();
  check(widget.handle_event(start, elem));
  check(widget.text() == committed);

  auto update = Event::composition_update("zh");
  check(widget.handle_event(update, elem));
  check(widget.text() == committed);

  auto end = Event::composition_end();
  check(widget.handle_event(end, elem));
  check(widget.text() == committed);

  check(widget.handle_event(Event::text_input("c"), elem));
  check(widget.text() == committed + "c");
}

template <typename WidgetT>
void require_caret_advances_with_text(WidgetT& widget, Element& elem,
                                      float expected_width) {
  float x0 = 0.0f;
  float y0 = 0.0f;
  float w0 = 0.0f;
  float h0 = 0.0f;
  widget.get_caret_rect(elem, x0, y0, w0, h0);

  check(x0 >= 0.0f);
  check(y0 >= 0.0f);
  check(approx_eq(w0, expected_width, 0.001f));
  check(h0 > 0.0f);

  check(widget.handle_event(Event::text_input("ab"), elem));

  float x1 = 0.0f;
  float y1 = 0.0f;
  float w1 = 0.0f;
  float h1 = 0.0f;
  widget.get_caret_rect(elem, x1, y1, w1, h1);

  check(x1 > x0);
  check(approx_eq(y1, y0, 0.001f));
  check(approx_eq(w1, expected_width, 0.001f));
  check(approx_eq(h1, h0, 0.001f));
}

template <typename WidgetT>
void require_focus_out_composition_cleanup_and_blink_contract(
    WidgetHarness<WidgetT>& harness, float blink_period_ms) {
  RecordingRenderer backend;
  Renderer renderer(&backend);

  check(harness.widget->handle_event(Event::text_input("ab"), *harness.elem));
  const std::string committed = harness.widget->text();

  auto start = Event::composition_start();
  auto update = Event::composition_update("zh");
  auto end = Event::composition_end();

  check(harness.widget->handle_event(start, *harness.elem));
  check(harness.widget->handle_event(update, *harness.elem));
  check(harness.widget->text() == committed);

  backend.begin_frame(320.0f, 200.0f, 1.0f);
  render_widget(*harness.widget, *harness.elem, renderer);
  check(std::any_of(backend.texts.begin(), backend.texts.end(),
                    [](const TextCall& call) { return call.text == "zh"; }));

  check(harness.widget->handle_event(end, *harness.elem));
  check(harness.widget->text() == committed);

  float caret_x = 0.0f;
  float caret_y = 0.0f;
  float caret_w = 0.0f;
  float caret_h = 0.0f;
  harness.widget->get_caret_rect(*harness.elem, caret_x, caret_y, caret_w, caret_h);

  backend.begin_frame(320.0f, 200.0f, 1.0f);
  render_widget(*harness.widget, *harness.elem, renderer);
  check(std::none_of(backend.texts.begin(), backend.texts.end(),
                     [](const TextCall& call) { return call.text == "zh"; }));
  check(std::any_of(backend.rects.begin(), backend.rects.end(),
                    [&](const DrawRectCall& call) {
                      return approx_eq(call.x, caret_x, 0.001f) &&
                             approx_eq(call.y, caret_y, 0.001f) &&
                             approx_eq(call.w, caret_w, 0.001f) &&
                             approx_eq(call.h, caret_h, 0.001f);
                    }));

  harness.box.update_time(blink_period_ms + 20.0f);
  backend.begin_frame(320.0f, 200.0f, 1.0f);
  render_widget(*harness.widget, *harness.elem, renderer);
  check(std::none_of(backend.rects.begin(), backend.rects.end(),
                     [&](const DrawRectCall& call) {
                       return approx_eq(call.x, caret_x, 0.001f) &&
                              approx_eq(call.y, caret_y, 0.001f) &&
                              approx_eq(call.w, caret_w, 0.001f) &&
                              approx_eq(call.h, caret_h, 0.001f);
                     }));

  harness.box.set_focus(nullptr);
  harness.box.update_time(blink_period_ms + 20.0f);
  backend.begin_frame(320.0f, 200.0f, 1.0f);
  render_widget(*harness.widget, *harness.elem, renderer);
  check(harness.widget->text() == committed);
  check(std::none_of(backend.texts.begin(), backend.texts.end(),
                     [](const TextCall& call) { return call.text == "zh"; }));
  check(std::none_of(backend.rects.begin(), backend.rects.end(),
                     [&](const DrawRectCall& call) {
                       return approx_eq(call.x, caret_x, 0.001f) &&
                              approx_eq(call.y, caret_y, 0.001f) &&
                              approx_eq(call.w, caret_w, 0.001f) &&
                              approx_eq(call.h, caret_h, 0.001f);
                     }));
}

template <typename WidgetT>
void require_change_callback_contract(WidgetHarness<WidgetT>& harness) {
  std::vector<std::string> changes;
  harness.widget->set_change_callback(
      [&](const std::string& text) { changes.push_back(text); });

  check(harness.widget->handle_event(Event::text_input("hi"), *harness.elem));
  check(changes.size() == 1);
  check(changes.back() == "hi");

  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::C), *harness.elem));
  check(changes.size() == 1);

  check(harness.widget->handle_event(ctrl_key(KeyCode::X), *harness.elem));
  check(changes.size() == 2);
  check(changes.back().empty());

  check(harness.widget->handle_event(ctrl_key(KeyCode::V), *harness.elem));
  check(changes.size() == 3);
  check(changes.back() == "hi");
}

template <typename WidgetT>
void require_select_all_replacement_contract(WidgetHarness<WidgetT>& harness) {
  check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
  check(harness.widget->text() == "X");
}

template <typename WidgetT>
void require_shortcut_entry_clipboard_contract(WidgetHarness<WidgetT>& harness) {
  std::vector<std::string> changes;
  harness.widget->set_change_callback(
      [&](const std::string& text) { changes.push_back(text); });

  check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
  check(changes.size() == 1);
  check(changes.back() == "hello");

  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->text() == "hello");
  check(changes.size() == 1);

  check(harness.widget->handle_event(ctrl_key(KeyCode::C), *harness.elem));
  check(harness.widget->text() == "hello");
  check(changes.size() == 1);

  check(harness.widget->handle_event(ctrl_key(KeyCode::X), *harness.elem));
  check(harness.widget->text().empty());
  check(changes.size() == 2);
  check(changes.back().empty());

  check(harness.widget->handle_event(ctrl_key(KeyCode::V), *harness.elem));
  check(harness.widget->text() == "hello");
  check(changes.size() == 3);
  check(changes.back() == "hello");
}

template <typename WidgetT, typename CursorGetter>
void require_selected_delete_contract(
    WidgetHarness<WidgetT>& harness,
    CursorGetter&& cursor_getter,
    KeyCode deletion_key) {
  check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
  check(harness.widget->handle_event(
      Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
  check(harness.widget->handle_event(
      Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));

  check(harness.widget->handle_event(Event::key_down(deletion_key), *harness.elem));
  check(harness.widget->text() == "hel");
  check(std::forward<CursorGetter>(cursor_getter)(*harness.widget) == 3);
}

int cursor_position_of(const InputWidget& widget) {
  return static_cast<int>(widget.cursor_pos());
}

int cursor_position_of(const TextAreaWidget& widget) {
  return widget.cursor_position();
}

template <typename WidgetT>
void require_selection_delete_contract(WidgetHarness<WidgetT>& harness, KeyCode key) {
  std::vector<std::string> changes;
  harness.widget->set_change_callback(
      [&](const std::string& text) { changes.push_back(text); });

  check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
  check(changes.size() == 1);
  check(changes.back() == "hello");

  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->handle_event(Event::key_down(key), *harness.elem));

  check(harness.widget->text().empty());
  check(cursor_position_of(*harness.widget) == 0);
  check(changes.size() == 2);
  check(changes.back().empty());
}

template<class Widget>
void check_emoji_editing(const char* tag, const StyleLayerSpec& styles) {
  RecordingRenderer backend;
  backend.emoji_advance = 31.0f;
  WidgetHarness<Widget> h(tag,styles);
  h.box.set_renderer(&backend);
  check(h.box.register_emoji_font("emoji.ttf","👩🏽‍💻\t\ue001\n🇸🇬\t\ue002\n👍🏽\t\ue003"));
  auto key = [&](KeyCode k) { check(h.widget->handle_event(Event::key_down(k),*h.elem)); };
  auto caret = [&] {
    float x, y, w, height;
    h.widget->get_caret_rect(*h.elem,x,y,w,height);
    return x;
  };
  for (std::string cluster : {"👩🏽‍💻","🇸🇬","👍🏽"}) {
    const auto original = cluster + "B";
    h.widget->set_text(original);
    key(KeyCode::Home);
    const float start = caret();
    key(KeyCode::Right);
    check(approx_eq(caret() - start,backend.emoji_advance,0.001f));
    key(KeyCode::Left);
    check(approx_eq(caret(),start,0.001f));
    const float x = h.elem->absolute_x() + start + backend.emoji_advance * .8f;
    const float y = h.elem->absolute_y() + 16.0f;
    check(h.widget->handle_event(Event::mouse_down(x,y),*h.elem));
    check(h.widget->handle_event(Event::mouse_up(x,y),*h.elem));
    check(approx_eq(caret() - start,backend.emoji_advance,0.001f));
    key(KeyCode::Backspace);
    check_equal(h.widget->text(),std::string("B"));
    check(h.widget->handle_event(ctrl_key(KeyCode::Z),*h.elem));
    check_equal(h.widget->text(),original);
    key(KeyCode::Home);
    check(h.widget->handle_event(Event::key_down(KeyCode::Right,static_cast<int>(KeyMod::Shift)),*h.elem));
    check_equal(h.widget->selected_text(),cluster);
    key(KeyCode::Delete);
    check_equal(h.widget->text(),std::string("B"));
  }
}

void require_input_undo_redo_shortcut_contract() {
  WidgetHarness<InputWidget> harness("input", kInputCss);

  check(harness.widget->handle_event(Event::text_input("a"), *harness.elem));
  check(harness.widget->handle_event(Event::text_input("b"), *harness.elem));
  check(harness.widget->text() == "ab");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "a");

  check(harness.widget->handle_event(ctrl_shift_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "ab");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "a");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Y), *harness.elem));
  check(harness.widget->text() == "ab");
}

void require_textarea_undo_redo_shortcut_contract() {
  WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

  check(harness.widget->handle_event(Event::text_input("a"), *harness.elem));
  check(harness.widget->handle_event(Event::text_input("b"), *harness.elem));
  check(harness.widget->text() == "ab");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "a");

  check(harness.widget->handle_event(ctrl_shift_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "ab");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "a");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Y), *harness.elem));
  check(harness.widget->text() == "ab");
}

void require_textarea_undo_redo_enter_contract() {
  WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

  check(harness.widget->handle_event(Event::text_input("a"), *harness.elem));
  check(harness.widget->handle_event(Event::text_input("b"), *harness.elem));
  check(harness.widget->handle_event(Event::key_down(KeyCode::Enter), *harness.elem));
  check(harness.widget->text() == "ab\n");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "ab");

  check(harness.widget->handle_event(ctrl_shift_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "ab\n");
}

void require_textarea_undo_redo_mouse_delete_contract() {
  WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

  check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));

  const float base_x = harness.elem->absolute_x();
  const float base_y = harness.elem->absolute_y();
  const float padding_left = 8.0f;
  const float padding_top = 6.0f;
  const float char_width = 12.0f;
  const float y = base_y + padding_top + 10.0f;

  check(harness.widget->handle_event(
      Event::mouse_down(base_x + padding_left + char_width * 1.1f, y), *harness.elem));
  check(harness.widget->handle_event(
      Event::mouse_move(base_x + padding_left + char_width * 4.1f, y), *harness.elem));
  check(harness.widget->handle_event(
      Event::mouse_up(base_x + padding_left + char_width * 4.1f, y), *harness.elem));

  check(harness.widget->handle_event(Event::key_down(KeyCode::Backspace), *harness.elem));
  check(harness.widget->text() == "ho");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text() == "hello");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Y), *harness.elem));
  check(harness.widget->text() == "ho");
}

void require_textarea_undo_redo_paste_contract() {
  WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

  check(harness.widget->handle_event(Event::text_input("hi"), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::C), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::X), *harness.elem));
  check(harness.widget->text().empty());

  check(harness.widget->handle_event(ctrl_key(KeyCode::V), *harness.elem));
  check(harness.widget->text() == "hi");

  check(harness.widget->handle_event(ctrl_key(KeyCode::Z), *harness.elem));
  check(harness.widget->text().empty());

  check(harness.widget->handle_event(ctrl_key(KeyCode::Y), *harness.elem));
  check(harness.widget->text() == "hi");
}

void require_textarea_navigation_clears_selection_before_text_input() {
  WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

  check(harness.widget->handle_event(Event::text_input("ab"), *harness.elem));

  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  check(harness.widget->handle_event(Event::key_down(KeyCode::End), *harness.elem));
  check(harness.widget->handle_event(Event::text_input("x"), *harness.elem));
  check(harness.widget->text() == "abx");
}

} // namespace

spec("TextEdit navigation and deletion preserve Unicode boundaries") {
  it("moves across two-byte and four-byte scalars in both directions") {
    std::string text = "aé🙂b";
    TextEdit edit;
    edit.init(&text, 10.0f, 20.0f);

    for (const int expected : {1, 3, 7, 8, 8}) {
      check(edit.key(static_cast<int>(KeyCode::Right)));
      check(edit.cursor() == expected);
      check_false(edit.has_selection());
    }
    for (const int expected : {7, 3, 1, 0, 0}) {
      check(edit.key(static_cast<int>(KeyCode::Left)));
      check(edit.cursor() == expected);
      check_false(edit.has_selection());
    }
    check(text == "aé🙂b");
  }

  it("keeps the shift anchor when reversing and collapses selections once") {
    std::string text = "aé🙂b";
    TextEdit edit;
    edit.init(&text, 10.0f, 20.0f);
    edit.set_cursor(1);

    check(edit.key(static_cast<int>(KeyCode::Right), true));
    check(edit.selected_text() == "é");
    check(edit.key(static_cast<int>(KeyCode::Right), true));
    check(edit.selected_text() == "é🙂");
    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check(edit.selected_text() == "é");
    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check_false(edit.has_selection());
    check(edit.cursor() == 1);
    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check(edit.selected_text() == "a");
    check(edit.key(static_cast<int>(KeyCode::Right)));
    check(edit.cursor() == 1);
    check_false(edit.has_selection());

    edit.set_cursor(7);
    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check(edit.selected_text() == "🙂");
    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check(edit.selected_text() == "é🙂");
    check(edit.key(static_cast<int>(KeyCode::Right), true));
    check(edit.selected_text() == "🙂");
    check(edit.key(static_cast<int>(KeyCode::Left)));
    check(edit.cursor() == 3);
    check_false(edit.has_selection());
    check(text == "aé🙂b");
  }

  it("clamps stale cursor and selection offsets after external text shortening") {
    std::string text = "abc";
    TextEdit edit;
    edit.init(&text, 10.0f, 20.0f);
    edit.set_cursor(3);
    text = "a";

    check(edit.key(static_cast<int>(KeyCode::Left), true));
    check(edit.cursor() == 0);
    check(edit.selected_text() == "a");
    text.clear();
    check(edit.key(static_cast<int>(KeyCode::Right), true));
    check(edit.cursor() == 0);
    check_false(edit.has_selection());
  }


  it("moves and deletes complete extended grapheme clusters") {
    const std::string combining = std::string("e") + "\xCC\x81";
    std::string text = std::string("A") + combining + "B";
    TextEdit edit;
    edit.init(&text, 10.0f, 20.0f);
    edit.set_cursor(1);

    check(edit.key(static_cast<int>(KeyCode::Right)));
    check(edit.cursor() == 4);
    check(edit.key(static_cast<int>(KeyCode::Left)));
    check(edit.cursor() == 1);

    check(edit.key(static_cast<int>(KeyCode::Delete)));
    check(text == "AB");
    check(edit.cursor() == 1);
    edit.undo();
    check(text == std::string("A") + combining + "B");
    check(edit.cursor() == 4);

    edit.set_cursor(4);
    check(edit.key(static_cast<int>(KeyCode::Backspace)));
    check(text == "AB");
    check(edit.cursor() == 1);
    edit.undo();
    check(text == std::string("A") + combining + "B");
    check(edit.cursor() == 4);
  }

  it("treats emoji ZWJ and regional-indicator pairs as one edit unit") {
    const std::string woman_technologist =
        "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB";
    const std::string flag_us =
        "\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8";

    for (const auto& cluster : {woman_technologist, flag_us}) {
      std::string text = std::string("A") + cluster + "B";
      TextEdit edit;
      edit.init(&text, 10.0f, 20.0f);
      edit.set_cursor(1);

      check(edit.key(static_cast<int>(KeyCode::Right)));
      check(edit.cursor() == static_cast<int>(1 + cluster.size()));
      check(edit.key(static_cast<int>(KeyCode::Backspace)));
      check(text == "AB");
      check(edit.cursor() == 1);
    }
  }

  it("uses Unicode default word-boundary segments for Ctrl navigation") {
    std::string text = std::string("\xC3\xA9") + "clair world";
    TextEdit edit;
    edit.init(&text, 10.0f, 20.0f);

    check(edit.key(static_cast<int>(KeyCode::Right), false, true));
    check(edit.cursor() == 7);  // éclair
    check(edit.key(static_cast<int>(KeyCode::Right), false, true));
    check(edit.cursor() == 8);  // space segment
    check(edit.key(static_cast<int>(KeyCode::Right), false, true));
    check(edit.cursor() == 13); // world

    check(edit.key(static_cast<int>(KeyCode::Left), false, true));
    check(edit.cursor() == 8);
    check(edit.key(static_cast<int>(KeyCode::Left), false, true));
    check(edit.cursor() == 7);
    check(edit.key(static_cast<int>(KeyCode::Left), false, true));
    check(edit.cursor() == 0);
  }
}

spec("Box exposes backend-neutral font registration") {
  it("forwards font lifecycle to the active renderer") {
    RecordingRenderer backend;
    Box box(&backend);

    check_true(box.register_font("Inter", "assets/Inter.ttf"));
    check(backend.registered_font == "Inter:assets/Inter.ttf");

    box.unregister_font("Inter");
    check(backend.unregistered_font == "Inter");
  }

  it("fails registration explicitly without a renderer") {
    Box box(nullptr);
    check_false(box.register_font("Inter", "assets/Inter.ttf"));
  }
}

template <typename WidgetT>
void require_clipboard_failure_preserves_text(WidgetHarness<WidgetT>& harness) {
  std::vector<std::string> changes;
  harness.widget->set_change_callback(
      [&](const std::string& value) { changes.push_back(value); });
  check(harness.widget->handle_event(Event::text_input("original"), *harness.elem));
  check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
  harness.clipboard.text = "old";
  harness.clipboard.fail_write = true;
  bool rejected = false;
  try {
    harness.widget->handle_event(ctrl_key(KeyCode::X), *harness.elem);
  } catch (const std::runtime_error&) { rejected = true; }
  check(rejected);
  check(harness.widget->text() == "original");
  check(harness.clipboard.text == "old");
  check(changes.size() == 1);
  harness.clipboard.fail_write = false;
  harness.clipboard.fail_read = true;
  rejected = false;
  try {
    harness.widget->handle_event(ctrl_key(KeyCode::V), *harness.elem);
  } catch (const std::runtime_error&) { rejected = true; }
  check(rejected);
  check(harness.widget->text() == "original");
  check(changes.size() == 1);
  harness.clipboard.fail_read = false;
  harness.clipboard.text.clear();
  check(harness.widget->handle_event(ctrl_key(KeyCode::V), *harness.elem));
  check(harness.widget->text() == "original");
  check(changes.size() == 1);
  check(harness.widget->handle_event(ctrl_key(KeyCode::X), *harness.elem));
  check(harness.widget->text().empty());
  check(harness.clipboard.text == "original");
}

spec("Native control surfaces") {
  it("honors zero widths, black borders and an explicit transparent fill across state changes") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* button = box.create_widget<ButtonWidget>("button", "button", "Save");
    auto* input = box.create_widget<InputWidget>("input", "input", "Name");
    auto* notes = box.create_widget<TextAreaWidget>("textarea", "notes", "Notes");
    auto* select = box.create_widget<SelectWidget>("select", "choice");
    auto* dropdown = box.create_widget<DropdownWidget>("button", "menu");
    for (auto* host : {button, input, notes, select, dropdown}) {
      root->append(host);
      host->add_class("control");
    }
    box.set_root(root);
    box.set_viewport(240, 200);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("control")}).set({
          {"width", "140px"},
          {"height", "40px"},
          {"border-radius", "0px"},
          {"border-width", "0px"},
          {"border-color", "#000000"},
          {"background-color", "#ffffff00"},
      });
      layer.rule({cls("control").state("focus")}).set("border-width", "3px");
      layer.rule({cls("control").state("hover")}).set("background-color", "#ff0000");
      layer.rule({cls("control").state("active")}).set("background-color", "#0000ff");
      return layer;
    }()));
    const auto verify = [](Element* host, float width, Color fill) {
      RenderCommandList commands(graphics::RendererCapabilities{});
      host->widget->emit_render_commands(*host, commands);
      float stroke = 0;
      bool filled = false;
      for (const auto& command : commands.commands()) {
        const auto* rect = std::get_if<DrawRectCommand>(&command);
        if (!rect || rect->width < 100) continue;
        check(rect->radius == 0);
        if (rect->stroke_width > 0) {
          stroke = rect->stroke_width;
          check(rect->stroke.color == Color::Black);
        }
        if (rect->fill.color.a > 0 && rect->fill.type == Paint::Type::Solid) {
          filled = true;
          check(rect->fill.color == fill);
        }
      }
      check(stroke == width);
      check(filled == (fill.a > 0));
    };
    box.update();
    for (auto* host : {button, input, notes, select, dropdown}) {
      verify(host, 0, Color{1, 1, 1, 0});
      host->add_state("focus");
      host->add_state("hover");
    }
    box.update();
    for (auto* host : {button, input, notes, select, dropdown}) {
      verify(host, 3, Color{1, 0, 0, 1});
      host->add_state("active");
    }
    box.update();
    for (auto* host : {button, input, notes, select, dropdown}) verify(host, 3, Color{0, 0, 1, 1});
  }
}

static Element* control_part(Element* host, const std::string& name) {
  Element* found = nullptr;
  host->for_each_child([&](Element* child) {
    const auto* part = child->attribute("part");
    if (part && *part == name) found = child;
  });
  return found;
}

spec("Navigation and calendar parts") {
  it("interpolates tab position with the indicator transition and settles exactly") {
    WidgetHarness<TabsWidget> h("tabs", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "44px"},
      });
      layer.rule({attr("part", "indicator")}).set({
          {"transition", "motion-progress 200ms linear"},
          {"background-color", "#ff0000"},
          {"border-radius", "0px"},
      });
      return layer;
    }()), TabsWidget::Variant::Segmented);
    h.widget->add_tab("One", "one");
    h.widget->add_tab("Two", "two");
    auto position = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      h.widget->emit_render_commands(*h.elem, out);
      for (const auto& cmd : out.commands())
        if (auto* r = std::get_if<DrawRectCommand>(&cmd))
          if (r->fill.color.r == 1 && r->fill.color.g == 0 && r->radius == 0) return r->x;
      return -1.f;
    };
    check(position() == 4);
    h.widget->set_active_index(1);
    check(position() == 4);
    h.box.update_time(100);
    check_equal(position(), 64.f);
    h.widget->set_active_index(0);
    check(std::abs(position() - 64) < .1f);
    h.box.update_time(100);
    check(std::abs(position() - 34) < .1f);
    h.box.update_time(800);
    check(position() == 4 && !h.widget->needs_frame_update(*h.elem));
  }

  it("uses panel progress for accordion layout and clicks during a reversal") {
    WidgetHarness<AccordionWidget> h("accordion", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "180px"},
      });
      layer.rule({attr("part", "header")}).set("height", "30px");
      layer.rule({attr("part", "panel")}).set({
          {"background-color", "#ff0000"},
          {"transition", "motion-progress 200ms linear"},
      });
      return layer;
    }()));
    auto& a = *h.widget;
    a.add_section("One", "one", 80);
    a.expand("one");
    a.add_section("Two", "two", 40);
    check_equal(*h.elem->attribute("data-expanded-id"), std::string("one"));
    auto panel = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      a.emit_render_commands(*h.elem, out);
      for (const auto& cmd : out.commands())
        if (auto* rect = std::get_if<DrawRectCommand>(&cmd))
          if (rect->fill.color.r == 1 && rect->fill.color.g == 0) return rect->height;
      return 0.f;
    };
    h.box.update_time(100);
    check_equal(panel(), 40.f);
    a.collapse("one");
    h.box.update_time(100);
    check(std::abs(panel() - 20) < .1f);
    check(!a.handle_event(Event::mouse_down(16, 44), *h.elem));
    check(a.handle_event(Event::mouse_down(16, 54), *h.elem));
    check(a.is_expanded("two"));
    h.box.update_time(600);
    check(panel() == 40 && !a.needs_frame_update(*h.elem));
    motion::set_reduced_motion(h.box, true);
    a.expand("one");
    check(panel() == 80 && !a.is_expanded("two") && !a.needs_frame_update(*h.elem));
    a.clear_sections();
    check(*h.elem->attribute("data-state") == "empty");
  }

  it("hits the current breadcrumb geometry without hover or an earlier paint") {
    WidgetHarness<BreadcrumbWidget> h("breadcrumb", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "290px"},
          {"height", "44px"},
          {"gap", "22px"},
      });
      layer.rule({id("subject").cls("tight")}).set("gap", "0px");
      return layer;
    }()));
    h.widget->set_items({{"one","A"},{"two","B"},{"last","C"}});
    std::string id;
    h.widget->set_click_callback([&](int, const std::string& key) { id = key; });
    auto press = [&](float x) { return h.widget->handle_event(Event::mouse_down(x, 10), *h.elem); };
    const auto& s = h.elem->computed_style();
    const float second = approximate_segmented_text_width(&s, "A") + approximate_segmented_text_width(&s, "/") + 1;
    check(!press(second));
    check(press(second + 44) && id == "two");
    h.elem->add_class("tight");
    h.box.update();
    check(press(second));
    h.widget->set_items({{"home","Home"}});
    check(!press(1));
  }

  it("draws dashed and dotted dividers without path support and honors zero stroke") {
    WidgetHarness<DividerWidget> h("divider", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "120px"},
          {"height", "60px"},
      });
      layer.rule({attr("part", "line")}).set("border", "2px dashed #ff0000");
      layer.rule({cls("dots")}).set("border-style", "dotted");
      layer.rule({cls("off")}).set("border-width", "0px");
      return layer;
    }()));
    graphics::RendererCapabilities caps{};
    caps.path_drawing = false;
    RenderCommandList dashed(caps);
    h.widget->emit_render_commands(*h.elem, dashed);
    check(dashed.commands().size() > 1);
    for (const auto& cmd : dashed.commands()) {
      const auto* line = std::get_if<DrawLineCommand>(&cmd);
      check(line && line->width == 2 && line->y1 == 30 && line->paint.color.r == 1);
    }
    auto* line = control_part(h.elem, "line");
    h.widget->set_orientation(DividerWidget::Orientation::Vertical);
    line->add_class("dots");
    h.box.update();
    RenderCommandList dots(caps);
    h.widget->emit_render_commands(*h.elem, dots);
    check(dots.commands().size() > 1);
    for (const auto& cmd : dots.commands()) {
      const auto* dot = std::get_if<DrawCircleCommand>(&cmd);
      check(dot && dot->cx == 60 && dot->radius == 1);
    }
    line->add_class("off");
    h.box.update();
    RenderCommandList off(caps);
    h.widget->emit_render_commands(*h.elem, off);
    check(off.commands().empty());
  }

  it("recolors cached calendar days and paints a transparent selection label once") {
    WidgetHarness<CalendarWidget> h("calendar", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "280px"},
          {"height", "200px"},
      });
      layer.rule({attr("part", "day")}).set("color", "#ff0000");
      layer.rule({id("subject").cls("night"), child_part("day")}).set("color", "#0000ff");
      layer.rule({attr("part", "selection")}).set({
          {"color", "#000000"},
          {"background-color", "transparent"},
      });
      return layer;
    }()));
    auto verify = [&](bool night) {
      RenderCommandList out(graphics::RendererCapabilities{});
      h.widget->emit_render_commands(*h.elem, out);
      int selected = 0;
      bool day = false;
      for (const auto& cmd : out.commands()) {
        if (auto* t = std::get_if<DrawTextCommand>(&cmd)) {
          if (t->text == "1") { ++selected; check(t->color == Color::Black); }
          if (t->text == "2") day = night ? t->color.b == 1 : t->color.r == 1;
        }
      }
      check(day && selected == 1);
    };
    verify(false);
    h.elem->add_class("night");
    h.box.update();
    verify(true);
    std::string value;
    h.widget->add_change_observer([&](const auto& day) { value = day; });
    check(h.widget->handle_event(Event::mouse_down(100, 90), *h.elem));
    check_equal(value, std::string("2024-01-02"));
  }

  it("matches tree row height to hit testing and disables zero height rows") {
    WidgetHarness<TreeWidget> h("tree", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "220px"},
          {"height", "96px"},
      });
      layer.rule({attr("part", "row")}).set("height", "20px");
      layer.rule({attr("part", "selection")}).set("background-color", "#ff0000");
      layer.rule({cls("off")}).set("height", "0px");
      return layer;
    }()));
    auto root = h.widget->add_node("root", "Parent");
    h.widget->add_node("child", "Child", root.get());
    h.widget->expand("root");
    check(h.widget->handle_event(Event::mouse_down(70, 24), *h.elem));
    check(h.widget->selected_node() && h.widget->selected_node()->id == "child");
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool selected = false;
    for (const auto& cmd : out.commands())
      if (auto* r = std::get_if<DrawRectCommand>(&cmd))
        if (r->y == 20 && r->height == 20 && r->fill.color.g == 0) selected = true;
    check(selected);
    control_part(h.elem, "row")->add_class("off");
    h.box.update();
    check(!h.widget->handle_event(Event::mouse_down(70, 24), *h.elem));
  }
}

spec("Native selection and feedback styles") {
  it("uses the live gap for both toggle paint and input without resizing") {
    WidgetHarness<ToggleGroupWidget> h("toggle-group", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "200px"},
          {"height", "36px"},
          {"gap", "20px"},
      });
      layer.rule({id("subject").cls("tight")}).set("gap", "0px");
      layer.rule({id("subject"), child_part("item")}).set({
          {"border-width", "0px"},
          {"border-radius", "0px"},
      });
      layer.rule({id("subject"), child_part("selection")}).set({
          {"background-color", "#ff0000"},
          {"color", "#000000"},
      });
      return layer;
    }()), std::vector<ToggleGroupWidget::Option>{{"a","First"},{"b","Last"}});
    auto& group_widget = *h.widget;
    check_equal(*h.elem->attribute("data-value"), std::string("a"));
    auto press = [&](float x) {
      return group_widget.handle_event(Event::mouse_down(h.elem->absolute_x() + x,
                                                         h.elem->absolute_y() + 12), *h.elem);
    };
    check(!press(101) && press(110));
    auto verify = [&](float width, float x) {
      RenderCommandList out(graphics::RendererCapabilities{});
      group_widget.emit_render_commands(*h.elem, out);
      bool selected = false, label = false;
      for (const auto& cmd : out.commands()) {
        if (auto* r = std::get_if<DrawRectCommand>(&cmd)) {
          check(r->width == width && r->radius == 0 && r->stroke_width == 0);
          if (r->x == x) selected = r->fill.color.r == 1 && r->fill.color.g == 0;
        }
        if (auto* t = std::get_if<DrawTextCommand>(&cmd))
          if (t->text == "Last") label = t->color == Color::Black;
      }
      check(selected && label);
    };
    verify(90, 110);
    h.elem->add_class("tight");
    h.box.update();
    check(press(101));
    verify(100, 100);
    group_widget.set_multi_select(true);
    group_widget.set_selected_indices({1, 1, -1, 7, 0});
    check_equal(*h.elem->attribute("data-selected-count"), std::string("2"));
    check(!h.elem->has_attribute("data-value") && !group_widget.is_selected(-1));
    check(press(101) && !group_widget.is_selected(1));
    group_widget.set_options({});
    check(!press(1) && *h.elem->attribute("data-state") == "empty");
  }

  it("preserves zero badge radius, black text, and a transparent background") {
    WidgetHarness<BadgeWidget> h("badge", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "64px"},
          {"height", "28px"},
          {"background-color", "transparent"},
          {"border", "1px solid #ff0000"},
          {"border-radius", "0px"},
          {"color", "#000000"},
      });
      return layer;
    }()));
    h.widget->set_count(102);
    check(h.widget->text() == "99+" && *h.elem->attribute("data-count") == "102");
    h.widget->set_text("New");
    check(!h.elem->has_attribute("data-count"));
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool edge = false, text = false;
    for (const auto& cmd : out.commands()) {
      if (auto* r = std::get_if<DrawRectCommand>(&cmd))
        edge = r->radius == 0 && r->fill.color.a == 0 && r->stroke_width == 1;
      if (auto* t = std::get_if<DrawTextCommand>(&cmd))
        text = t->text == "New" && t->color == Color::Black;
    }
    check(edge && text);
    h.widget->hide();
    RenderCommandList hidden(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, hidden);
    check(hidden.commands().empty());
  }

  it("separates the tooltip delay from its CSS fade and supports a zero width arrow") {
    WidgetHarness<TooltipWidget> h("tooltip", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "152px"},
          {"height", "38px"},
          {"background-color", "#ff0000"},
          {"transition", "opacity 200ms linear"},
      });
      layer.rule({id("subject").attr("data-state", "open")}).set("opacity", "1");
      layer.rule({
          {id("subject").attr("data-state", "closed")},
          {id("subject").attr("data-state", "delayed-open")}
      }).set("opacity", "0");
      layer.rule({id("subject"), child_part("arrow")}).set("width", "0px");
      return layer;
    }()), "Details");
    h.widget->set_delay(120);
    h.widget->show();
    h.widget->update(119, *h.elem);
    check(!h.widget->is_visible() && *h.elem->attribute("data-state") == "delayed-open");
    h.widget->update(1, *h.elem);
    h.box.update();
    check(h.widget->is_visible());
    h.box.update_time(100);
    auto opacity = [&] {
      return detail::sample_unit_interval(*h.elem, detail::StylePropertyId::Opacity,
                                           h.elem->computed_style().opacity);
    };
    check(opacity() > .4f && opacity() < .6f);
    h.box.update_time(110);
    h.widget->hide();
    h.widget->update(0, *h.elem);
    h.box.update();
    h.box.update_time(100);
    check(!h.widget->is_visible() && opacity() > .4f && opacity() < .6f);
    graphics::RendererCapabilities caps{};
    caps.path_drawing = true;
    RenderCommandList fading(caps);
    h.widget->emit_render_commands(*h.elem, fading);
    bool fill = false;
    for (const auto& cmd : fading.commands()) {
      check(!std::holds_alternative<FillPathCommand>(cmd));
      if (auto* r = std::get_if<DrawRectCommand>(&cmd))
        fill = r->fill.color.r == 1 && r->fill.color.g == 0 && r->fill.color.a == 1;
    }
    check(fill);
    h.box.update_time(110);
    RenderCommandList closed(caps);
    h.widget->emit_render_commands(*h.elem, closed);
    check(closed.commands().empty());
    motion::set_reduced_motion(h.box, true);
    h.widget->set_delay(0);
    h.widget->show();
    h.widget->update(0, *h.elem);
    h.box.update();
    check(h.widget->is_visible() && opacity() == 1);
  }

  it("releases a closing toast immediately while its default theme fades out") {
    WidgetHarness<ToastWidget> h("toast", kInputCss, "Saved");
    h.elem->focusable = true;
    h.elem->tab_index = 0;
    h.box.set_focus(nullptr);
    h.widget->set_duration(0);
    h.widget->show();
    h.box.update();
    h.box.update_time(220);
    h.box.update();
    h.box.set_focus(h.elem);
    check(!h.widget->is_inert() && h.elem->computed_style().opacity == 1);
    h.widget->hide();
    h.box.update();
    h.box.update_time(90);
    check(h.widget->is_inert() && h.box.focused_element() != h.elem);
    auto tab = Event::key_down(KeyCode::Tab);
    h.box.dispatch_event(tab);
    check(h.box.focused_element() != h.elem);
    auto hover = Event::mouse_move(h.elem->absolute_x() + 12, h.elem->absolute_y() + 14);
    h.box.dispatch_event(hover);
    check(h.box.hovered_element() != h.elem);
    const float fade = detail::sample_unit_interval(*h.elem, detail::StylePropertyId::Opacity,
                                                    h.elem->computed_style().opacity);
    check(fade > 0 && fade < 1);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    check(!out.commands().empty());
    h.box.update_time(100);
    RenderCommandList closed(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, closed);
    check(closed.commands().empty());
    h.elem->set_attribute("inert");
    h.widget->show();
    h.box.update();
    check(!h.widget->is_inert() && h.elem->has_attribute("inert"));
    h.box.dispatch_event(tab);
    check(h.box.focused_element() != h.elem);
    h.elem->remove_attribute("inert");
    h.box.dispatch_event(tab);
    check(h.box.focused_element() == h.elem);
  }

  it("uses toast part widths for the action, close and keyboard paths") {
    WidgetHarness<ToastWidget> h("toast", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "260px"},
          {"height", "48px"},
          {"color", "#000000"},
      });
      layer.rule({id("subject"), child_part("action")}).set({
          {"color", "#ff0000"},
          {"width", "84px"},
      });
      layer.rule({id("subject"), child_part("close")}).set("width", "24px");
      layer.rule({id("subject").cls("quiet"), child_part("action")}).set("width", "0px");
      return layer;
    }()), "Saved");
    h.box.set_focus(nullptr);
    h.widget->set_action("Undo");
    h.widget->set_duration(0);
    h.widget->show();
    h.widget->update(60000, *h.elem);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool red = false;
    for (const auto& cmd : out.commands())
      if (auto* t = std::get_if<DrawTextCommand>(&cmd))
        if (t->text == "Undo") red = t->color.r == 1 && t->color.g == 0;
    check(red);
    auto touch = [&](float x) {
      h.widget->handle_event(Event::mouse_down(x, 12), *h.elem);
      h.widget->handle_event(Event::mouse_up(x, 12), *h.elem);
    };
    touch(151);
    check(h.widget->is_visible());
    touch(152);
    check(!h.widget->is_visible());
    h.elem->add_class("quiet");
    h.widget->show();
    h.box.update();
    touch(228);
    check(!h.widget->handle_event(Event::key_down(KeyCode::Enter), *h.elem));
    check(h.widget->is_visible());
    touch(236);
    check(!h.widget->is_visible());
  }

  it("keeps dropzone error paint and the remove target independent of the accepted file") {
    WidgetHarness<DropzoneWidget> h("dropzone", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "260px"},
          {"height", "76px"},
          {"border-radius", "0px"},
      });
      layer.rule({id("subject"), child_part("error")}).set("color", "#ff0000");
      layer.rule({id("subject"), child_part("remove")}).set("width", "28px");
      return layer;
    }()), ".png", 500);
    check(h.widget->offer("one.png", 320));
    check(!h.widget->offer("bad.jpg", 400));
    h.box.update();
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool error = false, remove = false;
    for (const auto& cmd : out.commands()) {
      if (auto* r = std::get_if<DrawRectCommand>(&cmd))
        error = r->radius == 0 && r->stroke.color.r == 1 && r->stroke.color.g == 0;
      if (auto* c = std::get_if<DrawCircleCommand>(&cmd))
        if (c->cx == 246) remove = true;
    }
    check(error && remove);
    auto tap = [&](float x) {
      h.widget->handle_event(Event::mouse_down(x, 32), *h.elem);
      h.widget->handle_event(Event::mouse_up(x, 32), *h.elem);
    };
    tap(231);
    check_equal(h.widget->filename(), std::string("one.png"));
    tap(232);
    check(h.widget->filename().empty());
  }
}

spec("Native content and virtual parts") {
  it("updates pagination without hover, a preceding paint or a host resize") {
    WidgetHarness<PaginationWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "180px"},
      });
      layer.rule({id("subject")}).set({
          {"width", "300px"},
          {"height", "50px"},
          {"gap", "0px"},
      });
      layer.rule({id("subject"), child_part("page")}).set({
          {"width", "28px"},
          {"height", "40px"},
          {"border-radius", "0px"},
          {"border-width", "0px"},
      });
      layer.rule({id("subject"), child_part("current")}).set({
          {"background-color", "#ff0000"},
          {"color", "#000000"},
      });
      return layer;
    }()), 20, 1);
    auto& pages = *h.widget;
    pages.set_visible_pages(3);
    auto press = [&](int slot) {
      return pages.handle_event(Event::mouse_down(h.elem->absolute_x() + 28 * slot + 8,
                                                 h.elem->absolute_y() + 42), *h.elem);
    };
    check(!press(0));
    check(press(3) && pages.current_page() == 3);
    check(!press(5));
    check(press(6) && pages.current_page() == 20);
    check(press(3) && pages.current_page() == 17);
    pages.set_current_page(10);
    pages.set_show_prev_next(false);
    h.box.update();
    RenderCommandList commands(graphics::RendererCapabilities{});
    pages.emit_render_commands(*h.elem, commands);
    bool current = false;
    std::vector<std::string> labels;
    for (const auto& cmd : commands.commands()) {
      if (const auto* rect = std::get_if<DrawRectCommand>(&cmd)) {
        check(rect->height == 40 && rect->width == 28 && rect->radius == 0 && rect->stroke_width == 0);
        if (rect->fill.color.g == 0 && rect->fill.color.r == 1 && rect->x == 84) current = true;
      }
      if (const auto* text = std::get_if<DrawTextCommand>(&cmd)) {
        labels.push_back(text->text);
        if (text->text == "10") check(text->color == Color::Black);
      }
    }
    const std::vector<std::string> expected{"1","...","9","10","11","...","20"};
    check(current && labels == expected);
    check(press(4) && pages.current_page() == 11);
    pages.set_total_pages(2147483647);
    pages.handle_event(Event::key_down(KeyCode::End), *h.elem);
    pages.handle_event(Event::key_down(KeyCode::Right), *h.elem);
    check(pages.current_page() == 2147483647);
    pages.set_total_pages(0);
    check(pages.current_page() == 1 && pages.total_pages() == 1);
  }

  it("keeps graphemes intact and refreshes avatar shape, initials and status in place") {
    WidgetHarness<AvatarWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "64px"},
          {"height", "64px"},
          {"background-color", "transparent"},
      });
      layer.rule({id("subject"), child_part("face")}).set({
          {"width", "48px"},
          {"border-width", "1px"},
          {"border-color", "#000000"},
      });
      layer.rule({id("subject"), child_part("status")}).set({
          {"width", "10px"},
          {"border-width", "0px"},
      });
      layer.rule({id("subject").attr("data-status", "busy"), child_part("status")}).set("background-color", "#0000ff");
      return layer;
    }()), "Ada Lovelace");
    auto* initials = control_part(h.elem, "initials");
    auto* status = control_part(h.elem, "status");
    check(initials && initials->text() == "AL" && initials->width() == 48);
    check(status && !status->is_visible());
    h.widget->set_name(u8"林 明");
    h.widget->set_avatar_shape(AvatarWidget::AvatarShape::Square);
    h.widget->set_status(AvatarWidget::Status::Busy);
    h.box.update();
    check(initials && initials->text() == u8"林明");
    check(status && status->is_visible() && status->width() == 10 && status->x() == 46);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool face = false, dot = false;
    for (const auto& cmd : out.commands()) {
      if (const auto* rect = std::get_if<DrawRectCommand>(&cmd))
        face = rect->width == 48 && rect->radius == 0 && rect->fill.color.a == 0 &&
               rect->stroke_width == 1 && rect->stroke.color == Color::Black;
      if (const auto* circle = std::get_if<DrawCircleCommand>(&cmd))
        dot = circle->radius == 5 && circle->fill.color.b == 1 && circle->stroke_width == 0;
    }
    check(face && dot);
    h.widget->set_name(u8"e\u0301mile Young");
    check(initials && initials->text() == u8"E\u0301Y");
    h.widget->set_status(AvatarWidget::Status::None);
    h.box.update();
    check(status && !status->is_visible());
  }

  it("updates card panels and labels independently without cached geometry") {
    WidgetHarness<CardWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "210px"},
          {"height", "104px"},
          {"padding", "0px"},
          {"border-width", "0px"},
          {"border-radius", "0px"},
      });
      layer.rule({id("subject"), child_part("footer")}).set("height", "18px");
      return layer;
    }()));
    auto* title = control_part(h.elem, "title");
    auto* subtitle = control_part(h.elem, "subtitle");
    auto* header = control_part(h.elem, "header");
    auto* footer = control_part(h.elem, "footer");
    check(title && subtitle && header && footer);
    if (!title || !subtitle || !header || !footer) return;
    check(!header->is_visible() && !footer->is_visible());
    h.widget->set_has_header(true);
    h.widget->set_header_height(40);
    h.widget->set_has_footer(true);
    h.widget->set_title("One");
    h.widget->set_subtitle("Two");
    h.box.update();
    check(header->height() == 40 && footer->height() == 18 && footer->y() == 86);
    check(title->text() == "One" && title->x() == 0 && title->y() == 0);
    check(subtitle->text() == "Two" && subtitle->y() > 0);
    h.widget->set_title("");
    h.widget->set_has_header(false);
    h.widget->set_has_footer(false);
    h.box.update();
    check(!title->is_visible() && subtitle->is_visible() && subtitle->y() == 0);
    check(!header->is_visible() && !footer->is_visible());
  }

  it("recolors cached table rows and uses part heights for pointer selection") {
    WidgetHarness<TableWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "200px"},
          {"height", "110px"},
          {"border-width", "0px"},
      });
      layer.rule({id("subject"), child_part("header")}).set("height", "20px");
      layer.rule({id("subject"), child_part("row")}).set("height", "30px");
      layer.rule({id("subject"), child_part("selection")}).set("background-color", "#ff0000");
      layer.rule({id("subject").cls("dark"), child_part("selection")}).set("background-color", "#0000ff");
      layer.rule({id("subject").cls("empty"), child_part("row")}).set("height", "0px");
      return layer;
    }()));
    h.widget->add_column("Name");
    for (int i = 0; i < 300; ++i) h.widget->add_row({std::to_string(i)});
    h.box.update();
    check(h.elem->child_count() == 6);
    const auto press = Event::mouse_down(h.elem->absolute_x() + 10, h.elem->absolute_y() + 55);
    check(h.widget->handle_event(press, *h.elem));
    check(h.widget->selected_row() == 1);
    auto selected = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      h.widget->emit_render_commands(*h.elem, out);
      for (const auto& cmd : out.commands())
        if (const auto* rect = std::get_if<DrawRectCommand>(&cmd))
          if (rect->y == 50 && rect->height == 30) return rect->fill.color;
      return Color::Black;
    };
    const Color red{1,0,0,1}, blue{0,0,1,1};
    check(selected() == red && selected() == red);
    h.elem->add_class("dark");
    h.box.update();
    check(selected() == blue);
    h.elem->add_class("empty");
    h.box.update();
    check(selected() == Color::Black);
    check(!h.widget->handle_event(press, *h.elem));
  }
}

spec("Picker and data-table paint parts") {
  it("styles the command field and result separately and keeps native color picker chrome") {
    const StyleLayerSpec styles = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({id("subject")}).set({
          {"width", "300px"},
          {"height", "180px"},
          {"border-radius", "0px"},
          {"background-color", "#ff0000"},
      });
      layer.rule({attr("part", "field")}).set({
          {"background-color", "#00ff00"},
          {"border-radius", "0px"},
      });
      layer.rule({attr("part", "highlight")}).set({
          {"color", "#0000ff"},
          {"background-color", "#ff00ff"},
      });
      return layer;
    }());
    using Commands = std::vector<CommandPaletteWidget::Command>;
    WidgetHarness<CommandPaletteWidget> palette("command-palette", styles, Commands{{"go","Search here","",""}});
    RenderCommandList out(graphics::RendererCapabilities{});
    palette.widget->emit_render_commands(*palette.elem, out);
    bool field = false, result = false, text = false;
    for (const auto& command : out.commands()) {
      if (const auto* rect = std::get_if<DrawRectCommand>(&command)) {
        field |= rect->fill.color.g == 1 && rect->fill.color.r == 0 && rect->radius == 0;
        result |= rect->fill.color.r == 1 && rect->fill.color.b == 1 && rect->fill.color.g == 0;
      }
      if (const auto* label = std::get_if<DrawTextCommand>(&command))
        text |= label->text == "Search here" && label->color.b == 1 && label->color.r == 0;
    }
    check(field && result && text);
    WidgetHarness<ColorPickerWidget> picker("color-picker", styles);
    RenderCommandList picker_out(graphics::RendererCapabilities{});
    picker.widget->emit_render_commands(*picker.elem, picker_out);
    check(!picker_out.commands().empty());
    if (picker_out.commands().empty()) return;
    auto* rect = std::get_if<DrawRectCommand>(&picker_out.commands().front());
    check(rect && rect->radius == 0 && rect->fill.color.r == 1 && rect->fill.color.b == 0);
  }

  it("colors the chosen day and exposes the correct data-table row on a short header") {
    const StyleLayerSpec styles = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({id("subject")}).set({
          {"width", "300px"},
          {"height", "190px"},
          {"border-radius", "12px"},
      });
      layer.rule({attr("part", "endpoint")}).set({
          {"background-color", "#ff00ff"},
          {"color", "#000000"},
      });
      layer.rule({attr("part", "header")}).set("height", "25px");
      layer.rule({attr("part", "row")}).set("height", "40px");
      layer.rule({attr("part", "indicator")}).set("color", "#00ff00");
      return layer;
    }());
    WidgetHarness<DateRangeWidget> range("date-range", styles, "2028-02-12", "2028-03-15");
    range.widget->handle_event(Event::key_down(KeyCode::Enter), *range.elem);
    RenderCommandList calendar(graphics::RendererCapabilities{});
    range.widget->emit_render_commands(*range.elem, calendar);
    bool endpoint = false;
    for (const auto& command : calendar.commands())
      if (const auto* dot = std::get_if<DrawCircleCommand>(&command))
        endpoint |= dot->fill.color.r == 1 && dot->fill.color.b == 1 && dot->fill.color.g == 0;
    check(endpoint);

    using Columns = std::vector<DataTableWidget::Column>;
    using Rows = std::vector<DataTableWidget::Row>;
    WidgetHarness<DataTableWidget> data("data-table", styles, Columns{{"name","Name"}},
                                        Rows{{"one",{"First"}},{"two",{"Second"}}});
    const float x = data.elem->absolute_x() + 32, y = data.elem->absolute_y() + 68;
    data.widget->handle_event(Event::mouse_down(x,y), *data.elem);
    data.widget->handle_event(Event::mouse_up(x,y), *data.elem);
    check(data.widget->selected_row() == 1);
    graphics::RendererCapabilities caps{};
    caps.rounded_clip = false;
    RenderCommandList out(caps);
    data.widget->emit_render_commands(*data.elem, out);
    bool checked = false;
    for (const auto& command : out.commands())
      if (const auto* dot = std::get_if<DrawCircleCommand>(&command))
        checked |= dot->cy == 85 && dot->fill.color.g == 1 && dot->fill.color.b == 0;
    check(checked);
  }
}

spec("Stepper parts and direct input") {
  it("hits asymmetric buttons before hover and updates text and limits without a frame tick") {
    WidgetHarness<StepperWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "160px"},
      });
      layer.rule({id("subject")}).set({
          {"width", "160px"},
          {"height", "42px"},
      });
      layer.rule({id("subject"), child_tag("increment")}).set("width", "52px");
      layer.rule({id("subject"), child_tag("decrement")}).set("width", "18px");
      layer.rule({id("subject"), child_tag("increment").state("disabled")}).set("color", "#ff0000");
      return layer;
    }()), 1, 0, 3, 2);
    auto* minus = control_part(h.elem, "decrement");
    auto* plus = control_part(h.elem, "increment");
    auto* value = control_part(h.elem, "value");
    check(minus && plus && value);
    if (!minus || !plus || !value) return;
    check(minus->width() == 18 && plus->width() == 52);
    check(value->width() == 90 && value->text() == "1");
    const float x = h.elem->absolute_x(), y = h.elem->absolute_y() + 35;
    const auto press = [&](float dx) {
      return h.widget->handle_event(Event::mouse_down(x + dx, y), *h.elem);
    };
    int changes = 0;
    h.widget->set_change_callback([&](int) { ++changes; });
    check(press(110));
    check(h.widget->value() == 3 && value->text() == "3");
    check(plus->has_state("disabled"));
    check(h.elem->attribute("aria-valuenow") && *h.elem->attribute("aria-valuenow") == "3");
    h.box.update();
    const Color red{1, 0, 0, 1};
    check(plus->computed_style().text_color == red);
    press(150);
    check(changes == 1);
    h.widget->handle_event(Event::mouse_move(x + 8, y), *h.elem);
    check(minus->is_hover());
    check(!press(20));
    check(changes == 1);
    check(press(17));
    check(h.widget->value() == 1 && !plus->has_state("disabled"));
    h.widget->handle_event(Event::key_down(KeyCode::Down), *h.elem);
    check(h.widget->value() == 0 && minus->has_state("disabled") && !minus->is_hover());
    h.widget->set_min_value(5);
    check(h.widget->value() == 5 && h.widget->max_value() == 5);
    h.widget->set_max_value(-2);
    check(h.widget->value() == -2 && h.widget->min_value() == -2);
  }

  it("keeps a zero width button inert and clamps large steps without integer overflow") {
    WidgetHarness<StepperWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "120px"},
          {"height", "32px"},
      });
      layer.rule({id("subject"), child_tag("decrement")}).set("width", "0px");
      return layer;
    }()), 2147483640, 1, 2147483647, 20);
    const float x = h.elem->absolute_x(), y = h.elem->absolute_y() + 10;
    check(!h.widget->handle_event(Event::mouse_down(x + 2, y), *h.elem));
    h.widget->handle_event(Event::mouse_down(x + 115, y), *h.elem);
    check(h.widget->value() == 2147483647);
  }
}

spec("Combobox part geometry") {
  it("shares virtual row styling, clipping, scroll and hit tests across both controls") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* select = box.create_widget<SelectWidget>("select", "choice");
    auto* dropdown = box.create_widget<DropdownWidget>("button", "menu");
    auto* choice = static_cast<SelectWidget*>(select->widget);
    auto* menu = static_cast<DropdownWidget*>(dropdown->widget);
    choice->set_items({{"A", "a"}, {"B", "b", true}, {"C", "c"}, {"D", "d"}});
    choice->set_selected_index(0);
    for (const auto& label : {"A", "B", "C", "D"}) menu->add_option(label, label, *label == 'B');
    menu->set_selected_index(0);
    root->append(select);
    root->append(dropdown);
    box.set_root(root);
    box.set_viewport(320, 320);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "320px"},
      });
      layer.rule({role("combobox")}).set({
          {"width", "165px"},
          {"height", "48px"},
      });
      layer.rule({attr("part", "arrow")}).set({
          {"width", "18px"},
          {"height", "9px"},
      });
      layer.rule({attr("part", "popup")}).set({
          {"max-height", "50px"},
          {"background-color", "#00ff00"},
      });
      layer.rule({attr("part", "option")}).set({
          {"height", "25px"},
          {"color", "#0000ff"},
      });
      layer.rule({attr("part", "selection")}).set("background-color", "#ff0000");
      layer.rule({attr("part", "highlight")}).set("background-color", "#ff00ff");
      layer.rule({attr("part", "disabled-option")}).set("color", "#ffff00");
      return layer;
    }()));
    box.update();
    for (auto* host : {select, dropdown}) {
      for (const auto* name : {"popup", "option", "highlight", "selection", "disabled-option"}) {
        const auto* layer = control_part(host, name);
        check(layer && !layer->is_visible());
      }
      auto* arrow = control_part(host, "arrow");
      check(arrow && arrow->width() == 18 && arrow->height() == 9);
      auto* label = control_part(host, "label");
      check(label && label->text() == "A");
      auto* w = host->widget;
      const float x = host->absolute_x() + 12;
      const float top = host->absolute_y() + 48 + (host == select ? 0 : 4);
      check(w->handle_event(Event::mouse_down(x, host->absolute_y() + 46), *host));
      check(w->has_overlay());
      check(w->handle_event(Event::mouse_down(x, top + 26), *host));
      check(w->handle_event(Event::mouse_up(x, top + 26), *host));
      check(w->has_overlay());
      RenderCommandList commands(graphics::RendererCapabilities{});
      w->emit_overlay_commands(*host, commands);
      bool panel = false, selected = false, disabled = false;
      for (const auto& cmd : commands.commands()) {
        if (auto* r = std::get_if<DrawRectCommand>(&cmd)) {
          if (r->height == 50 && r->y == top && r->fill.color.g == 1) panel = true;
          if (r->height == 25 && r->y == top && r->fill.color.r == 1) selected = true;
        }
        if (auto* t = std::get_if<DrawTextCommand>(&cmd)) {
          if (t->text == "B" && t->color.r == 1 && t->color.g == 1) disabled = true;
          check(t->text != "C" && t->text != "D");
        }
      }
      check(panel && selected && disabled);
      w->handle_event(Event::mouse_wheel(x, top + 10, 0, -4), *host);
      w->handle_event(Event::mouse_move(x, top + 10), *host);
      RenderCommandList scrolled(graphics::RendererCapabilities{});
      w->emit_overlay_commands(*host, scrolled);
      bool highlighted = false;
      for (const auto& cmd : scrolled.commands()) {
        if (auto* r = std::get_if<DrawRectCommand>(&cmd))
          if (r->y == top && r->height == 25 && r->fill.color.r == 1 && r->fill.color.b == 1)
            highlighted = true;
      }
      check(highlighted);
      check(w->handle_event(Event::mouse_down(x, top + 10), *host));
      check(w->handle_event(Event::mouse_up(x, top + 10), *host));
      check(!w->has_overlay() && label && label->text() == "C");
      box.set_focus(host);
      w->handle_event(Event::key_down(KeyCode::Enter), *host);
      w->handle_event(Event::key_down(KeyCode::Down), *host);
      w->handle_event(Event::key_down(KeyCode::Enter), *host);
      check(label && label->text() == "D");
    }
  }

  it("keeps capture during a swipe and commits the tapped row on release") {
    const StyleLayerSpec styles = ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({id("subject")}).set({
          {"width", "160px"},
          {"height", "44px"},
      });
      layer.rule({id("subject"), child_tag("option")}).set("height", "30px");
      layer.rule({id("subject"), child_tag("popup")}).set("max-height", "60px");
      return layer;
    }());
    const auto swipe = [](auto& h) {
      const auto send = [&](Event event) {
        h.box.dispatch_event(event);
        h.box.update();
      };
      send(Event::mouse_down(15, 20));
      send(Event::mouse_up(15, 20));
      check(h.box.capturing_element() == h.elem);
      send(Event::mouse_down(15, 97));
      send(Event::mouse_move(15, 35));
      send(Event::mouse_up(15, 35));
      check(h.widget->selected_index() == -1);
      check(h.box.capturing_element() == h.elem);
      send(Event::mouse_down(15, 55));
      check(h.widget->selected_index() == -1);
      send(Event::mouse_up(15, 55));
      check(h.widget->selected_index() == 2);
      check(!h.widget->has_overlay() && !h.box.capturing_element());
    };
    WidgetHarness<SelectWidget> select("div", styles, std::vector<std::string>{"A","B","C","D"});
    swipe(select);
    WidgetHarness<DropdownWidget> menu("div", styles);
    for (const auto* option : {"A","B","C","D"}) menu.widget->add_option(option, option);
    swipe(menu);
  }

  it("shares the CSS reveal clock between painting and input and respects reduced motion") {
    WidgetHarness<SelectWidget> h("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("reveal", {
          {"motion-progress", {{0.0f, 0}, {1.0f, 1}}},
          {"opacity", {{0.0f, 0.2}, {1.0f, 1}}}
      });
      layer.rule({id("subject")}).set({
          {"width", "160px"},
          {"height", "44px"},
      });
      layer.rule({id("subject"), child_tag("option")}).set("height", "30px");
      layer.rule({id("subject").attr("data-state", "open"), child_tag("popup")}).set("animation", "reveal 200ms linear both");
      return layer;
    }()), std::vector<std::string>{"First", "Second"});
    auto bounds = [&]() {
      RenderCommandList commands(graphics::RendererCapabilities{});
      h.widget->emit_overlay_commands(*h.elem, commands);
      for (const auto& c : commands.commands())
        if (const auto* rect = std::get_if<DrawRectCommand>(&c))
          return std::make_pair(rect->height, rect->fill.color.a);
      return std::make_pair(0.0f, 0.0f);
    };
    h.widget->set_expanded(true);
    h.box.update();
    check(!h.widget->needs_frame_update(*h.elem));
    check(bounds().first == 0);
    h.box.update_time(100);
    const auto half = bounds();
    check(std::abs(half.first - 30) < .01f);
    check(std::abs(half.second - .6f) < .01f);
    const auto press = Event::mouse_down(h.elem->absolute_x() + 10, h.elem->absolute_y() + 90);
    h.widget->handle_event(press, *h.elem);
    check(h.widget->selected_index() == -1 && !h.widget->is_expanded());
    h.box.update();
    motion::set_reduced_motion(h.box, true);
    h.widget->set_expanded(true);
    h.box.update();
    check(bounds().first == 60);
    h.widget->handle_event(press, *h.elem);
    check(h.widget->selected_index() == 1);
  }

  it("never paints or selects a collapsed list even when the trigger is taller than a row") {
    for (const auto& key : {"height", "max-height"}) {
      WidgetHarness<SelectWidget> h("div", ([&] {
        using namespace gUIkits::style;
        StyleLayerSpec layer;
        layer.rule({id("subject")}).set({{"width", "160px"}, {"height", "48px"}});
        layer.rule({id("subject"), child_tag(std::string(key) == "height" ? "option" : "popup")})
            .set(key, "0px");
        return layer;
      }()), std::vector<std::string>{"A", "B"});
      h.widget->set_expanded(true);
      RenderCommandList commands(graphics::RendererCapabilities{});
      h.widget->emit_overlay_commands(*h.elem, commands);
      check(commands.commands().empty());
      h.widget->handle_event(Event::mouse_down(h.elem->absolute_x() + 4, h.elem->absolute_y() + 49), *h.elem);
      check(h.widget->selected_index() == -1);
    }
  }
}

spec("Mobile widgets") {
  it("centers button icons and invalidates cached strokes on path, state or renderer changes") {
    WidgetHarness<ButtonWidget> h("button",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "44px"},
          {"height", "44px"},
          {"color", "#147aff"},
      });
      layer.rule({id("subject"), child_part("icon")}).set({
          {"width", "20px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    auto& button = *h.widget;
    graphics::Transform icon_transform;
    auto paint = [&](bool supported = true) {
      graphics::RendererCapabilities caps;
      caps.path_drawing = supported;
      RenderCommandList commands(caps);
      button.emit_render_commands(*h.elem, commands);
      commands.validate_snapshot();
      for (const auto& cmd : commands.commands()) {
        if (const auto* set = std::get_if<SetTransformCommand>(&cmd))
          icon_transform = set->transform;
        if (const auto* path = std::get_if<StrokePathCommand>(&cmd))
          return *path;
      }
      return StrokePathCommand{};
    };
    check(paint().d.empty());
    button.set_icon_path("M4 12 H20");
    const auto minus = paint();
    check_equal(minus.d, button.icon_path());
    check(std::abs(graphics::tx(icon_transform) - 12.f) < .01f);
    check(std::abs(graphics::ty(icon_transform) - 12.f) < .01f);
    check(minus.paint.color.b > .95f && minus.paint.color.r < .1f);
    check_equal(paint().d, minus.d);
    check(paint(false).d.empty());
    button.set_icon_path("M4 12 H20 M12 4 V20");
    check_equal(paint().d, button.icon_path());
    button.set_disabled(true);
    check(paint().paint.color.a < minus.paint.color.a);
    button.set_loading(true);
    check(paint().d != button.icon_path());
    button.set_loading(false);
    button.set_icon_path("");
    check(paint().d.empty());
  }

  it("releases a cancelled button press without a click or a lingering transform") {
    WidgetHarness<ButtonWidget> h("button", kInputCss, "Book");
    int clicks = 0;
    h.elem->on_click([&] {
      ++clicks;
      h.widget->set_loading(true);
    });
    auto send = [&](Event e) {
      h.box.dispatch_event(e);
      h.box.update_time(16);
      h.box.update();
    };
    send(Event::mouse_down(20, 18));
    check(h.widget->wants_mouse_capture());
    send(Event::mouse_up(-1, -1));
    check(!h.widget->wants_mouse_capture() && !h.elem->has_state("active"));
    check_equal(clicks, 0);
    send(Event::mouse_down(20, 18));
    send(Event::mouse_up(20, 18));
    check_equal(clicks, 1);
    check(!h.widget->wants_mouse_capture() && h.widget->is_loading());
    h.widget->set_loading(false);
    send(Event::mouse_down(20, 18));
    h.box.set_focus(nullptr);
    check(!h.widget->wants_mouse_capture());
    send(Event::mouse_up(-1, -1));
    check_equal(clicks, 1);
  }

  it("keeps the selected underline tab readable and reachable when the strip overflows") {
    WidgetHarness<TabsWidget> h("tabs", kInputCss);
    auto& tabs = *h.widget;
    std::vector<std::string> changes;
    tabs.set_change_callback([&](int, const auto& id) { changes.push_back(id); });
    for (int i = 0; i < 8; ++i)
      tabs.add_tab("Station " + std::to_string(i), std::to_string(i), nullptr, i == 1);
    auto widths = tabs.header_widths(*h.elem);
    check(widths.size() == 8 && widths.front() > 80 && widths.back() == 0);
    auto click = [&](float x) {
      auto event = Event::mouse_down(x, h.elem->height() / 2);
      tabs.handle_event(event, *h.elem);
    };
    click(5);
    check(changes.empty());
    for (int i = 0; i < 8 && tabs.active_index() < 7; ++i) {
      const auto before = tabs.active_index();
      click(h.elem->width() - 5);
      check(tabs.active_index() > before && tabs.active_index() != 1);
    }
    check(tabs.active_index() == 7 && !changes.empty());
    const auto count = changes.size();
    click(h.elem->width() - 5);
    check(changes.size() == count);
    widths = tabs.header_widths(*h.elem);
    check(widths.front() == 0 && widths.back() > 80);
    click(5);
    check(tabs.active_index() < 7);
    auto key = [&](KeyCode code) {
      auto event = Event::key_down(code);
      check(tabs.handle_event(event, *h.elem));
      check(tabs.header_widths(*h.elem).at(tabs.active_index()) > 0);
    };
    key(KeyCode::Home);
    key(KeyCode::Right);
    check(tabs.active_index() == 2);
    key(KeyCode::End);
    check(tabs.active_index() == 7);
    key(KeyCode::Right);
    check(tabs.active_index() == 0);
    h.elem->set_layout_bounds(0, 0, 1600, 40);
    for (float width : tabs.header_widths(*h.elem)) check(width > 80);
  }

  it("clips long headers at grapheme boundaries and only paints the current page") {
    WidgetHarness<TabsWidget> h("tabs", kInputCss);
    auto& tabs = *h.widget;
    const std::string emoji = "👩🏽‍💻";
    std::string long_label;
    for (int i = 0; i < 18; ++i) long_label += emoji;
    tabs.add_tab(long_label, "one");
    tabs.add_tab("Other", "two");
    auto paint = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      tabs.emit_render_commands(*h.elem, out);
      std::string drawn;
      for (const auto& cmd : out.commands()) {
        if (const auto* text = std::get_if<DrawTextCommand>(&cmd)) {
          drawn += text->text;
          check(text->y >= 0 && text->y < h.elem->height());
        }
      }
      return drawn;
    };
    auto layout = tabs.header_layout(*h.elem);
    check(layout.previous == -1 && layout.next == 1 && layout.inset > 0);
    check(std::abs(2 * layout.inset + layout.widths[0] - h.elem->width()) < .01f);
    auto drawn = paint();
    check(drawn.size() > 3 && drawn.substr(drawn.size() - 3) == "...");
    drawn.resize(drawn.size() - 3);
    check(drawn.size() % emoji.size() == 0 && long_label.find(drawn) == 0);
    tabs.set_active_index(1);
    check_equal(paint(), std::string("Other"));
    layout = tabs.header_layout(*h.elem);
    check(layout.previous == 0 && layout.next == -1 && layout.widths[0] == 0);
    tabs.remove_tab("two");
    check(tabs.header_layout(*h.elem).inset == 0 && tabs.active_id() == "one");
    tabs.clear_tabs();
    check(tabs.header_widths(*h.elem).empty() && paint().empty());
  }

  it("commits a segmented choice only on matching release and skips disabled options") {
    WidgetHarness<TabsWidget> h("tabs", kInputCss, TabsWidget::Variant::Segmented);
    auto& tabs = *h.widget;
    tabs.add_tab("System", "auto");
    tabs.add_tab("Light", "light", nullptr, true);
    tabs.add_tab("Dark", "dark");
    std::vector<std::string> changes;
    tabs.add_change_observer([&](const auto& id) { changes.push_back(id); });
    const float w = tabs.header_widths(*h.elem).front();
    check(std::abs(w * 3 - h.elem->width()) < .01f);
    auto send = [&](Event e) { tabs.handle_event(e, *h.elem); };
    send(Event::mouse_down(2.5f * w, 15));
    send(Event::mouse_up(.5f * w, 15));
    send(Event::mouse_down(2.5f * w, 15));
    send(Event::focus_out());
    send(Event::mouse_up(2.5f * w, 15));
    send(Event::mouse_down(1.5f * w, 15));
    send(Event::mouse_up(1.5f * w, 15));
    check(changes.empty());
    send(Event::key_down(KeyCode::Right));
    check_equal(tabs.active_id(), std::string("dark"));
    check_equal(changes.size(), std::size_t(1));
    send(Event::key_down(KeyCode::Right));
    check_equal(tabs.active_id(), std::string("auto"));
    check_equal(changes.size(), std::size_t(2));
  }

  it("slides a mobile tab indicator only after first paint and snaps with reduced motion") {
    WidgetHarness<TabsWidget> h("tabs", kInputCss, TabsWidget::Variant::Floating);
    auto& tabs = *h.widget;
    tabs.add_tab("A", "first");
    tabs.add_tab("B", "second");
    auto paint = [&] {
      RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
      tabs.emit_render_commands(*h.elem, commands);
    };
    paint();
    check(!tabs.needs_frame_update(*h.elem));
    tabs.set_active_index(1);
    paint();
    check(tabs.needs_frame_update(*h.elem));
    tabs.update(16, *h.elem);
    check(tabs.needs_frame_update(*h.elem));
    motion::set_reduced_motion(h.box, true);
    paint();
    check(!tabs.needs_frame_update(*h.elem));
  }

  it("sorts numeric columns stably and reports the selected source row after a keyboard sort") {
    using Columns = std::vector<DataTableWidget::Column>;
    using Rows = std::vector<DataTableWidget::Row>;
    Columns columns{{"flight", "Flight"}, {"price", "Price", 1, true, "¥"}};
    Rows rows{{"B", {"Blue", "100"}}, {"G", {"Green", "9"}}, {"R", {"Red", "9"}}};
    WidgetHarness<DataTableWidget> h("data-table",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "300px"},
          {"height", "180px"},
      });
      return layer;
    }()),
        columns, rows, "price");
    std::vector<std::string> edits;
    h.widget->add_edit_observer([&](const auto& id) { edits.push_back(id); });
    h.widget->set_text_value("B");
    auto key = [&](KeyCode key) { h.widget->handle_event(Event::key_down(key), *h.elem); };
    key(KeyCode::Right);
    key(KeyCode::Enter);
    check_equal(h.widget->selected_row(), 2);
    check_equal(h.widget->row_at(0).value, std::string("G"));
    check_equal(h.widget->row_at(1).value, std::string("R"));
    key(KeyCode::Enter);
    check(h.widget->descending());
    check_equal(h.widget->row_at(1).value, std::string("G"));
    check_equal(h.widget->selected_row(), 0);
    check(edits.empty());
    key(KeyCode::End);
    key(KeyCode::Space);
    check_equal(edits.size(), std::size_t(1));
    check_equal(edits.back(), std::string("R"));
    auto item = h.widget->activated_item(*h.elem, Event::change("R"));
    check(item && item->id == "R" && item->series == "price" && item->value == 9);
    key(KeyCode::Space);
    check_equal(h.widget->selected_row(), -1);
    check(edits.back().empty());
    check_throws_as(h.widget->set_text_value("missing"), std::invalid_argument);
    check_throws_as(h.widget->sort_by(-1, false), std::out_of_range);
  }

  it("rejects ambiguous or malformed table models") {
    using Columns = std::vector<DataTableWidget::Column>;
    using Rows = std::vector<DataTableWidget::Row>;
    Columns columns{{"price", "Price", 1, true}};
    Rows duplicate{{"A", {"100"}}, {"A", {"200"}}};
    Rows invalid{{"A", {"19usd"}}};
    Rows short_row{{"A", {}}};
    check_throws_as(DataTableWidget(columns, duplicate), std::invalid_argument);
    check_throws_as(DataTableWidget(columns, invalid), std::invalid_argument);
    check_throws_as(DataTableWidget(columns, short_row), std::invalid_argument);
    check_throws_as(DataTableWidget(columns, Rows{}, "unknown"), std::invalid_argument);
    columns.push_back(columns.front());
    check_throws_as(DataTableWidget(columns, Rows{}), std::invalid_argument);
  }

  it("scrolls a short table without activating a row or changing its sort") {
    using Columns = std::vector<DataTableWidget::Column>;
    using Rows = std::vector<DataTableWidget::Row>;
    WidgetHarness<DataTableWidget> h("data-table",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "200px"},
          {"height", "108px"},
      });
      return layer;
    }()),
        Columns{{"place", "Place"}}, Rows{{"a", {"A"}}, {"b", {"B"}}, {"c", {"C"}}, {"d", {"D"}}});
    auto send = [&](Event e) { h.widget->handle_event(e, *h.elem); };
    send(Event::mouse_down(50, 90));
    check(h.widget->wants_mouse_capture());
    send(Event::mouse_move(50, -30));
    send(Event::mouse_up(50, -30));
    check(!h.widget->wants_mouse_capture() && h.widget->text_value().empty());
    send(Event::mouse_down(50, 85));
    send(Event::mouse_up(50, 85));
    check_equal(h.widget->text_value(), std::string("d"));
    send(Event::mouse_down(50, 10));
    h.box.set_focus(nullptr);
    send(Event::mouse_up(50, 10));
    check_equal(h.widget->sort_column(), -1);
  }

  it("validates file metadata and preserves the previous file when replacement fails") {
    check_throws_as(DropzoneWidget("jpg"), std::invalid_argument);
    check_throws_as(DropzoneWidget(".jpg", 0), std::invalid_argument);
    WidgetHarness<DropzoneWidget> h("dropzone",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "288px"},
          {"height", "78px"},
      });
      return layer;
    }()),
        ".PNG, .jpeg", 500);
    int requests = 0;
    std::vector<std::string> changes;
    h.widget->set_browse_callback([&] { ++requests; });
    h.widget->add_change_observer([&](const auto& name) { changes.push_back(name); });
    h.widget->set_drag_over(true);
    check_equal(*h.elem->attribute("data-state"), std::string("dragging"));
    check(h.widget->offer("folder/行程.PnG", 500));
    check_equal(h.widget->filename(), std::string("行程.PnG"));
    auto meta = h.widget->activated_item(*h.elem, Event::change("行程.PnG"));
    check(meta && meta->value == 500 && meta->series == "bytes");
    h.widget->handle_event(Event::key_down(KeyCode::Enter), *h.elem);
    check_equal(requests, 1);
    check(!h.widget->offer("fake.jpeg.txt", 10));
    check(!h.widget->offer("empty.jpeg", 0));
    check(!h.widget->offer("unknown.jpeg", -1));
    check(!h.widget->offer("large.jpeg", 501));
    check(!h.widget->offer("bad\nname.jpeg", 200));
    check(!h.widget->offer(std::string(1024, 'x') + ".png", 10));
    check_equal(changes.size(), std::size_t(1));
    check_equal(h.widget->filename(), std::string("行程.PnG"));
    check(h.widget->offer("C:\\sample\\" + std::string(350, 'x') + "✈️.jpeg", 220));
    check_equal(h.widget->filename(), std::string(350, 'x') + "✈️.jpeg");
    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, commands);
    check(!commands.commands().empty());
    h.widget->handle_event(Event::key_down(KeyCode::Delete), *h.elem);
    check(h.widget->filename().empty() && h.widget->bytes() == 0 && changes.back().empty());
    check_equal(changes.size(), std::size_t(3));
  }

  it("pauses a toast while held and expires a repeated message on its new deadline") {
    WidgetHarness<ToastWidget> h("toast", kInputCss);
    h.box.set_focus(nullptr);
    h.widget->set_duration(800);
    int dismissals = 0;
    auto id = h.widget->add_edit_observer([&](const std::string& value) {
      check(value.empty());
      ++dismissals;
    });
    h.widget->set_text_value("Saved");
    h.box.update_time(700);
    check(h.widget->is_visible());
    h.elem->set_attribute("data-key", "again");
    h.box.update_time(250);
    check(h.widget->is_visible());
    h.widget->handle_event(Event::mouse_down(60, 16), *h.elem);
    h.box.update_time(1300);
    check(h.widget->is_visible() && h.widget->wants_mouse_capture());
    h.widget->handle_event(Event::mouse_up(60, 16), *h.elem);
    for (int i = 0; i < 50; ++i)
      h.box.update_time(16);
    check(!h.widget->is_visible() && h.widget->text_value().empty());
    check_equal(dismissals, 1);
    h.widget->set_text_value("Saved");
    h.widget->set_text_value("");
    check_equal(dismissals, 1);
    motion::set_reduced_motion(h.box, true);
    h.widget->set_text_value("Saved");
    h.box.update_time(800);
    check(!h.widget->is_visible());
    check_equal(dismissals, 2);
    check(h.widget->remove_edit_observer(id));
  }

  it("keeps a floating hint near its anchor and falls back when the preferred side is full") {
    WidgetHarness<TooltipWidget> h("tooltip", kInputCss, "Details");
    auto* button = h.box.create("button", "price");
    h.root->append(button);
    h.box.update();
    h.widget->set_anchor("price");
    h.elem->set_attribute("data-open", "true");
    button->set_layout_bounds(273, 2, 36, 32);
    h.widget->update(160, *h.elem);
    check(h.widget->is_visible());
    check(h.widget->resolved_side() == TooltipWidget::Position::Bottom);
    check_equal(h.widget->text(), std::string("Details"));
    button->set_layout_bounds(2, 160, 36, 32);
    h.elem->set_text("2 × 80");
    h.widget->update(16, *h.elem);
    check(h.widget->resolved_side() == TooltipWidget::Position::Top);
    check_equal(h.widget->text(), std::string("2 × 80"));
    h.widget->set_position(TooltipWidget::Position::Left);
    h.widget->update(16, *h.elem);
    check(h.widget->resolved_side() == TooltipWidget::Position::Right);
    button->set_layout_bounds(340, 2, 36, 32);
    h.widget->update(16, *h.elem);
    check(!h.widget->is_visible());
    h.widget->set_anchor("missing");
    h.widget->update(100, *h.elem);
    check(!h.widget->is_visible());
  }

  it("filters commands by label or alias and clears the query through the editor") {
    using Commands = std::vector<CommandPaletteWidget::Command>;
    Commands duplicate{{"one", "A", "", ""}, {"one", "B", "", ""}};
    check_throws_as(CommandPaletteWidget{duplicate}, std::invalid_argument);
    Commands places{{"one", "沙漠", "Shamo desert", "3"},
                    {"two", "海岛", "haidao island", "4"}};
    WidgetHarness<CommandPaletteWidget> h("command-palette",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "300px"},
          {"height", "190px"},
      });
      return layer;
    }()), places);
    h.widget->set_text("sHAmo");
    check_equal(h.widget->match_count(), std::size_t(1));
    h.box.update();
    auto pointer = [&](float x, float y) {
      return Event::mouse_down(h.elem->absolute_x() + x, h.elem->absolute_y() + y);
    };
    h.widget->handle_event(pointer(280, 20), *h.elem);
    check(h.widget->text_value().empty());
    check_equal(h.widget->match_count(), std::size_t(2));
    h.widget->handle_event(Event::text_input("海"), *h.elem);
    check_equal(h.widget->match_count(), std::size_t(1));
    h.widget->handle_event(Event::text_input("漠"), *h.elem);
    check_equal(h.widget->match_count(), std::size_t(0));
    h.widget->handle_event(Event::key_down(KeyCode::Backspace), *h.elem);
    check_equal(h.widget->text_value(), std::string("海"));
    check_equal(h.widget->match_count(), std::size_t(1));
  }

  it("opens a preselected interval and keeps it when an invalid replacement is rejected") {
    WidgetHarness<DateRangeWidget> h("date-range", kInputCss, "2028-01-01", "2028-03-31", 7);
    h.widget->set_interval("2028-02-28", "2028-03-01");
    check_equal(h.widget->cursor().month, 2);
    check_equal(h.widget->nights(), 2);
    check_throws_as(h.widget->set_interval("2028-03-01", "2028-02-28"), std::invalid_argument);
    check_throws_as(h.widget->set_interval("2028-02-28", "2028-03-15"), std::invalid_argument);
    check_throws_as(h.widget->set_interval("2027-12-31", "2028-01-02"), std::invalid_argument);
    check_throws_as(h.widget->set_interval("2028-03-31", "2028-04-01"), std::invalid_argument);
    check_equal(h.widget->interval(), std::string("2028-02-28/2028-03-01"));
  }

  it("counts leap days, respects the maximum stay and restores a committed range on blur") {
    check_throws_as(DateRangeWidget("2027-02-29", "2027-03-15"), std::invalid_argument);
    check_throws_as(DateRangeWidget("2028-02-28", "2028-02-28"), std::invalid_argument);
    check_throws_as(DateRangeWidget("2028-02-28", "2028-03-31", -1), std::invalid_argument);
    WidgetHarness<DateRangeWidget> h("date-range", kInputCss, "2028-02-28", "2028-03-15", 2);
    auto key = [&](KeyCode code) { h.widget->handle_event(Event::key_down(code), *h.elem); };
    key(KeyCode::Left);
    check_equal(h.widget->cursor().day, 28);
    key(KeyCode::Enter);
    key(KeyCode::Right);
    check_equal(h.widget->cursor().day, 29);
    key(KeyCode::Right);
    key(KeyCode::Right);
    key(KeyCode::Enter);
    check(h.widget->picking_end() && h.widget->interval().empty());
    key(KeyCode::Left);
    key(KeyCode::Enter);
    check_equal(h.widget->interval(), std::string("2028-02-28/2028-03-01"));
    check_equal(h.widget->nights(), 2);
    key(KeyCode::End);
    check_equal(h.widget->cursor().day, 15);
    key(KeyCode::Enter);
    check(!h.widget->picking_end());
    key(KeyCode::Left);
    key(KeyCode::Enter);
    check(h.widget->picking_end());
    h.box.set_focus(nullptr);
    check(!h.widget->picking_end());
    check_equal(h.widget->cursor().day, 28);
    check_equal(h.widget->nights(), 2);
  }

  it("requires a release on the same date and accepts a cross-year stay") {
    WidgetHarness<DateRangeWidget> h("date-range",
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "280px"},
          {"height", "200px"},
      });
      return layer;
    }()),
        "2027-12-01", "2028-01-31");
    const float x = h.elem->absolute_x() + 20, y = h.elem->absolute_y() + 90;
    h.widget->handle_event(Event::mouse_down(x, y), *h.elem);
    check(h.widget->wants_mouse_capture() && !h.widget->picking_end());
    h.widget->handle_event(Event::mouse_up(x + 40, y), *h.elem);
    check(!h.widget->wants_mouse_capture() && !h.widget->picking_end());
    for (auto code : {KeyCode::End, KeyCode::Space, KeyCode::Right, KeyCode::Enter})
      h.widget->handle_event(Event::key_down(code), *h.elem);
    check_equal(h.widget->interval(), std::string("2027-12-31/2028-01-01"));
    check_equal(h.widget->nights(), 1);
  }

  it("rejects invalid snap points, initial selections, images and durations") {
    check_throws_as(BottomSheetWidget("30%,30%,90%"), std::invalid_argument);
    check_throws_as(BottomSheetWidget("30%,50%,110%"), std::invalid_argument);
    check_throws_as(BottomSheetWidget("30%,50%"), std::invalid_argument);
    check_throws_as(BottomSheetWidget("30%,50%,90%extra"), std::invalid_argument);
    check_throws_as(CarouselWidget(std::vector<std::string>{}), std::invalid_argument);
    check_throws_as(CarouselWidget({"img"}, 1, 1), std::invalid_argument);
    check_throws_as(NumberFlowWidget(-1), std::invalid_argument);
  }

  it("styles OTP slots and uses their gap and caret width for IME bounds") {
    WidgetHarness<InputOtpWidget> h("input-otp", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "190px"},
          {"height", "48px"},
          {"gap", "10px"},
      });
      layer.rule({attr("part", "cell")}).set({
          {"background-color", "#ff0000"},
          {"border-radius", "0px"},
      });
      layer.rule({attr("part", "focus")}).set({
          {"border-color", "#0000ff"},
          {"border-width", "3px"},
      });
      layer.rule({attr("part", "caret")}).set("width", "4px");
      return layer;
    }()), 4);
    h.widget->set_text_value("123");
    h.widget->handle_event(Event::mouse_down(54, 24), *h.elem);
    float x, y, w, height;
    h.widget->get_caret_rect(*h.elem, x, y, w, height);
    check_equal(h.widget->cursor_pos(), 1u);
    check_equal(x, 58.f);
    check_equal(w, 4.f);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    int slots = 0, focused = 0;
    for (const auto& cmd : out.commands()) {
      auto* r = std::get_if<DrawRectCommand>(&cmd);
      if (!r || r->width != 38) continue;
      ++slots;
      check(r->radius == 0 && r->fill.color.r == 1 && r->fill.color.g == 0);
      if (r->stroke_width == 3 && r->stroke.color.b == 1 && r->x == 51) ++focused;
    }
    check(slots == 4 && focused == 1);
  }

  it("lays out carousel indicators and hides the entire strip at zero height") {
    WidgetHarness<CarouselWidget> h("carousel", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "100px"},
      });
      layer.rule({attr("part", "indicators")}).set({
          {"top", "10px"},
          {"height", "18px"},
          {"gap", "4px"},
      });
      layer.rule({attr("part", "current")}).set({
          {"width", "18px"},
          {"background-color", "#0000ff"},
      });
      layer.rule({cls("off")}).set("height", "0px");
      return layer;
    }()), std::vector<std::string>{"a", "b", "c"});
    auto draw = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      h.widget->emit_render_commands(*h.elem, out);
      int count = 0;
      for (const auto& cmd : out.commands()) {
        if (auto* r = std::get_if<DrawRectCommand>(&cmd)) {
          if (count == 0) check(r->width == 56 && r->y == 10);
          if (count == 1) check(r->width == 18 && r->fill.color.r == 0 && r->fill.color.b == 1);
          ++count;
        }
      }
      return count;
    };
    check_equal(draw(), 4);
    control_part(h.elem, "indicators")->add_class("off");
    h.box.update();
    check_equal(draw(), 0);
  }

  it("styles the lifted row and ordinal without adding one element per item") {
    WidgetHarness<SortableListWidget> h("sortable-list", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "150px"},
      });
      layer.rule({attr("part", "active")}).set({
          {"background-color", "#ff0000"},
          {"border-width", "3px"},
      });
      layer.rule({attr("part", "ordinal")}).set("color", "#0000ff");
      return layer;
    }()));
    h.elem->set_text("One\nTwo\nThree");
    h.box.update();
    check(h.widget->handle_event(Event::mouse_down(200, 25), *h.elem));
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    int held = 0;
    for (const auto& cmd : out.commands())
      if (auto* r = std::get_if<DrawRectCommand>(&cmd))
        if (r->stroke_width == 3 && r->fill.color.g == 0 && r->stroke.color.b == 1) ++held;
    check_equal(held, 1);
    check_equal(h.elem->children().size(), 4u);
  }

  it("resolves sheet height before its percentage children on initial layout and resize") {
    WidgetHarness<BottomSheetWidget> h("bottom-sheet", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).apply("w-full h-full");
      layer.rule({id("subject")}).apply("absolute bottom-0 w-full");
      layer.rule({id("child")}).apply("absolute top-0 w-full h-[50%]");
      layer.rule({attr("part", "handle")}).set({
          {"width", "42px"},
          {"height", "4px"},
      });
      return layer;
    }()), "20%,50%,80%");
    auto* child = h.box.create("div", "child");
    h.elem->append(child);
    h.box.update();
    check_equal(h.elem->height(), 100.f);
    check_equal(child->height(), 50.f);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    check_equal(out.commands().size(), 1u);
    for (const auto& cmd : out.commands()) {
      auto* r = std::get_if<DrawRectCommand>(&cmd);
      check(r && r->width == 42 && r->height == 4);
    }
    h.box.set_viewport(320, 400);
    h.box.update();
    check_equal(child->height(), 100.f);
    motion::set_reduced_motion(h.box, true);
    h.widget->snap(2);
    h.box.update();
    check_equal(child->height(), 160.f);
  }

  it("runs overlapping button ripples from CSS and retires the spinner when idle") {
    WidgetHarness<ButtonWidget> h("button", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "120px"},
          {"height", "40px"},
      });
      layer.rule({id("subject"), child_part("ripple-layer")}).set({
          {"color", "#ff0000"},
          {"transition", "motion-progress 200ms linear"},
      });
      return layer;
    }()), "Save");
    auto tick = [&](float ms) { h.box.update_time(ms); h.box.update(); };
    auto press = [&](float x) {
      h.widget->handle_event(Event::mouse_down(x, 20), *h.elem);
      h.widget->handle_event(Event::mouse_up(x, 20), *h.elem);
    };
    auto ripples = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      h.widget->emit_part_render_commands(*h.elem, *h.widget->ripple_layer_element(),
                                          "ripple-layer", out);
      std::vector<DrawCircleCommand> result;
      for (const auto& command : out.commands())
        if (auto* c = std::get_if<DrawCircleCommand>(&command)) result.push_back(*c);
      return result;
    };
    press(20);
    tick(50);
    press(60);
    tick(50);
    const auto waves = ripples();
    check_equal(waves.size(), 2u);
    if (waves.size() == 2) {
      check(waves[0].cx == 20 && waves[0].fill.color.r == 1 && waves[0].fill.color.g == 0);
      check(std::abs(waves[0].radius - std::hypot(100.f, 20.f) / 2) < .01f);
      check(waves[0].fill.color.a == .5f && waves[1].fill.color.a == .75f);
    }
    tick(100);
    check_equal(ripples().size(), 1u);
    tick(50);
    check(!h.widget->needs_frame_update(*h.elem) && !h.box.needs_animation_frame());
    h.widget->set_loading(true);
    tick(0);
    tick(250);
    check(std::abs(motion::progress(*h.widget->spinner_element()) - .25f) < .001f);
    h.widget->set_loading(false);
    tick(0);
    check_false(h.box.needs_animation_frame());
    motion::set_reduced_motion(h.box, true);
    press(40);
    check(!h.widget->needs_frame_update(*h.elem));
  }

  it("measures a zero gap and follows the checkbox presentation on reversal") {
    WidgetHarness<CheckboxWidget> h("checkbox", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("accent-color", "#ff0000");
      layer.rule({id("subject")}).set({
          {"gap", "0px"},
          {"height", "32px"},
      });
      layer.rule({id("subject"), child_part("indicator")}).set("transition", "motion-progress 200ms linear");
      return layer;
    }()), "Test", false);
    auto* mark = h.widget->indicator_element();
    auto* box = h.widget->box_element();
    check_equal(h.widget->label_element()->x(), box->width());
    auto tick = [&](float ms) { h.box.update_time(ms); h.box.update(); };
    h.widget->set_checked(true);
    h.box.update();
    tick(100);
    check_equal(mark->width(), box->width() / 2);
    check(box->computed_style().background_color.r == 1 && box->computed_style().background_color.g == 0);
    h.widget->set_checked(false);
    h.box.update();
    check_equal(mark->width(), box->width() / 2);
    tick(100);
    check(mark->width() < box->width() / 2);
    tick(100);
    check(!mark->is_visible() && !h.box.needs_animation_frame());
    motion::set_reduced_motion(h.box, true);
    h.widget->set_checked(true);
    h.box.update();
    check(mark->width() == box->width() && !h.box.needs_animation_frame());
  }

  it("uses the switch thumb transition with a right-to-left label") {
    WidgetHarness<SwitchWidget> h("switch", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"direction", "rtl"},
          {"gap", "12px"},
          {"width", "200px"},
          {"height", "40px"},
      });
      layer.rule({id("subject"), child_part("thumb")}).set("transition", "motion-progress 100ms linear");
      return layer;
    }()), "Mode", false);
    auto* thumb = h.widget->thumb_element();
    auto* label = h.widget->label_element();
    auto* track = h.widget->track_element();
    check(std::abs(label->x() + label->width() + 12 - track->x()) < .01f);
    const float off = thumb->x();
    h.widget->set_checked(true);
    h.box.update();
    h.box.update_time(50);
    h.box.update();
    const float mid = thumb->x();
    h.box.update_time(50);
    h.box.update();
    check(off > mid && mid > thumb->x() && std::abs(2 * mid - off - thumb->x()) < .01f);
    check_false(h.box.needs_animation_frame());
  }

  it("maps input to a short slider track and lets CSS show the value during drag") {
    WidgetHarness<SliderWidget> h("slider", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "200px"},
          {"height", "48px"},
      });
      layer.rule({id("subject"), child_part("track")}).set("width", "100px");
      layer.rule({id("subject").attr("data-dragging", ""), child_part("value")}).set("display", "block");
      return layer;
    }()));
    auto& slider = *h.widget;
    check_false(slider.value_element()->is_visible());
    check(slider.handle_event(Event::mouse_down(75, 22), *h.elem));
    h.box.update();
    check_equal(slider.value(), 25.f);
    check(slider.value_element()->is_visible());
    check(std::abs(slider.thumb_element()->computed_style().transform_scale - 1.2f) < .001f);
    check(slider.handle_event(Event::focus_out(), *h.elem));
    h.box.update();
    check(!slider.wants_mouse_capture() && !slider.value_element()->is_visible());
  }

  it("samples progress fill keyframes and cancels animation for a determinate value") {
    WidgetHarness<ProgressBarWidget> h("progress", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "200px"},
          {"height", "16px"},
      });
      return layer;
    }()), 40.f, true);
    auto* fill = h.widget->fill_element();
    auto tick = [&](float ms) { h.box.update_time(ms); h.box.update(); };
    check(std::abs(fill->x() - 70) < .01f);
    tick(375);
    check(std::abs(fill->x() - 140) < .01f && h.box.needs_animation_frame());
    tick(750);
    check(std::abs(fill->x()) < .01f);
    motion::set_reduced_motion(h.box, true);
    tick(0);
    check(std::abs(fill->x() - 70) < .01f && !h.box.needs_animation_frame());
    h.widget->set_indeterminate(false);
    motion::set_reduced_motion(h.box, false);
    tick(0);
    check(fill->x() == 0 && fill->width() == 80 && !h.box.needs_animation_frame());
  }

  it("uses the animated modal bounds for a close hit and reverses without jumping") {
    WidgetHarness<ModalWidget> h("modal", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({attr("part", "panel")}).set({
          {"width", "180px"},
          {"height", "200px"},
          {"background-color", "#ff0000"},
          {"transition", "motion-progress 200ms linear"},
      });
      return layer;
    }()), "Title");
    auto& m = *h.widget;
    int closed = 0;
    m.set_close_callback([&] { ++closed; });
    m.set_side(ModalWidget::Side::Right);
    m.set_close_on_overlay(false);
    auto position = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      m.emit_render_commands(*h.elem, out);
      for (const auto& cmd : out.commands())
        if (auto* r = std::get_if<DrawRectCommand>(&cmd))
          if (r->fill.color.r == 1 && r->fill.color.g == 0) return r->x;
      return -1.f;
    };
    check(m.is_inert());
    m.open();
    h.box.update_time(100);
    check_equal(position(), 152.f);
    h.box.set_focus(h.elem);
    h.box.set_mouse_capture(h.elem);
    check(m.handle_event(Event::mouse_down(298, 28), *h.elem));
    m.close();
    check(closed == 1 && m.is_inert());
    check(!h.box.capturing_element() && !h.box.focused_element());
    h.box.update_time(100);
    check_equal(position(), 158.f);
    m.open();
    check_equal(position(), 158.f);
    h.box.update_time(800);
    check(position() == 140 && !m.needs_frame_update(*h.elem));
    motion::set_reduced_motion(h.box, true);
    m.close();
    check(position() == -1 && !m.needs_frame_update(*h.elem));
  }

  it("runs spinner variants from a CSS clock and retires that clock at stop") {
    WidgetHarness<SpinnerWidget> h("spinner", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("subject")}).set({
          {"width", "32px"},
          {"height", "32px"},
          {"color", "#ff0000"},
      });
      layer.rule({attr("part", "track")}).set({
          {"color", "#0000ff"},
          {"border-width", "4px"},
      });
      return layer;
    }()));
    auto tick = [&](float ms) { h.box.update_time(ms); h.box.update(); };
    tick(250);
    check(std::abs(motion::progress(*h.elem) - .25f) < .001f);
    check_false(h.widget->needs_frame_update(*h.elem));
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, out);
    bool track = false;
    for (const auto& cmd : out.commands())
      if (auto* c = std::get_if<DrawCircleCommand>(&cmd))
        track = c->stroke.color.b == 1 && c->stroke_width == 4;
    check(track);
    h.widget->set_variant(SpinnerWidget::Variant::Bars);
    tick(0);
    RenderCommandList bars(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.elem, bars);
    check_equal(bars.commands().size(), 3u);
    h.widget->stop();
    tick(0);
    check_false(h.box.needs_animation_frame());
    h.widget->start();
    tick(0);
    tick(500);
    check(std::abs(motion::progress(*h.elem) - .5f) < .001f);
    motion::set_reduced_motion(h.box, true);
    tick(0);
    check_false(h.box.needs_animation_frame());
  }

  it("normalizes OTP values and reports only edits, including a single clipboard paste") {
    check_throws_as(InputOtpWidget(0), std::invalid_argument);
    check_throws_as(InputOtpWidget(13), std::invalid_argument);
    WidgetHarness<InputOtpWidget> h("input-otp", kInputCss, 4);
    std::vector<std::string> changes;
    auto observer = h.widget->add_edit_observer(
        [&](const auto& value) { changes.push_back(value); });
    InputWidget& input = *h.widget;
    input.set_text("01-x222");
    check_equal(input.text(), std::string("0122"));
    input.set_text_value("01");
    check_equal(input.text(), std::string("01"));
    check(changes.empty());
    h.box.update();
    h.clipboard.text = "0 3-4 5 6";
    check(input.handle_event(ctrl_key(KeyCode::V), *h.elem));
    check_equal(changes.size(), std::size_t(1));
    check_equal(changes.front(), std::string("0345"));
    check_equal(input.text(), std::string("0345"));
    input.handle_event(Event::text_input("9"), *h.elem);
    check_equal(changes.size(), std::size_t(1));
    input.handle_event(Event::key_down(KeyCode::Backspace), *h.elem);
    check_equal(input.text(), std::string("034"));
    input.select_all();
    input.handle_event(Event::text_input("ab"), *h.elem);
    check_equal(input.text(), std::string("034"));
    input.handle_event(Event::text_input("7"), *h.elem);
    check_equal(input.text(), std::string("7"));
    check_equal(changes.size(), std::size_t(3));
    check(input.remove_edit_observer(observer));
  }

  it("preserves readonly and disabled OTPs, including across shortcut edits") {
    WidgetHarness<InputOtpWidget> h("input-otp", kInputCss);
    h.widget->set_text_value("3456");
    h.widget->set_readonly(true);
    h.clipboard.text = "111111";
    h.widget->handle_event(ctrl_key(KeyCode::V), *h.elem);
    h.widget->handle_event(Event::text_input("999999"), *h.elem);
    check_equal(h.widget->text_value(), std::string("3456"));
    h.widget->set_readonly(false);
    h.widget->set_disabled(true);
    check(!h.widget->wants_text_input());
    check(!h.widget->handle_event(Event::mouse_down(10, 15), *h.elem));
    check(!h.widget->handle_event(Event::text_input("1"), *h.elem));
    check_equal(h.widget->text_value(), std::string("3456"));
  }

  it("publishes one reordered list and discards stale drags when the model changes") {
    WidgetHarness<SortableListWidget> h("sortable-list", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "150px"},
      });
      return layer;
    }()));
    h.elem->set_text("One\nTwo\nThree");
    h.box.update();
    std::vector<std::string> changes;
    h.widget->add_change_observer([&](const auto& value) { changes.push_back(value); });
    auto send = [&](Event e) { return h.widget->handle_event(e, *h.elem); };
    check(send(Event::mouse_down(200, 25)));
    check(send(Event::mouse_move(200, 126)));
    check(h.widget->wants_mouse_capture());
    check(h.widget->needs_frame_update(*h.elem));
    check(changes.empty());
    check(send(Event::key_down(KeyCode::Escape)));
    check(!h.widget->wants_mouse_capture());
    check_equal(h.elem->text(), std::string("One\nTwo\nThree"));
    check(send(Event::mouse_down(200, 25)));
    check(send(Event::mouse_up(200, 125)));
    check_equal(changes.size(), std::size_t(1));
    check_equal(changes.front(), std::string("Two\nThree\nOne"));
    check(send(Event::mouse_down(200, 25)));
    h.elem->set_text("New\nItems");
    check(!send(Event::mouse_up(200, 125)));
    check(!h.widget->wants_mouse_capture());
    check_equal(changes.size(), std::size_t(1));
    check_equal(h.elem->text(), std::string("New\nItems"));
    motion::set_reduced_motion(h.box, true);
    check(send(Event::mouse_down(200, 25)));
    check(send(Event::mouse_move(200, 126)));
    check(!h.widget->needs_frame_update(*h.elem));
    check(send(Event::mouse_up(200, 126)));
    check_equal(h.elem->text(), std::string("Items\nNew"));
  }

  it("commits one page per swipe and emits only changed indices") {
    WidgetHarness<CarouselWidget> h("carousel", kInputCss,
                                   std::vector<std::string>{"a", "b", "c"});
    std::vector<std::string> changes;
    h.widget->add_change_observer([&](const auto& value) { changes.push_back(value); });
    check(h.widget->handle_event(Event::mouse_down(180, 20), *h.elem));
    check(h.widget->wants_mouse_capture());
    h.widget->handle_event(Event::mouse_move(-360, 20), *h.elem);
    h.widget->handle_event(Event::mouse_up(-360, 20), *h.elem);
    check(!h.widget->wants_mouse_capture());
    check_equal(h.widget->index(), 1);
    motion::set_reduced_motion(h.box, true);
    h.widget->handle_event(Event::key_down(KeyCode::End), *h.elem);
    h.widget->handle_event(Event::key_down(KeyCode::Right), *h.elem);
    check_equal(changes.size(), std::size_t(2));
    check_equal(changes[0], std::string("1"));
    check_equal(changes[1], std::string("2"));
    h.widget->set_text_value("0");
    check_equal(h.widget->index(), 0);
    check_equal(h.widget->text_value(), std::string("0"));
    check_equal(changes.size(), std::size_t(2));
    check_throws_as(h.widget->set_text_value("3"), std::invalid_argument);
    check_throws_as(h.widget->set_text_value("1x"), std::invalid_argument);
    check(!h.widget->needs_frame_update(*h.elem));
  }

  it("maps carousel travel to a shared timeline including delayed and shorter tracks") {
    WidgetHarness<CarouselWidget> h("carousel", kInputCss,
                                   std::vector<std::string>{"a", "b", "c"});
    h.root->set_attribute("data-motion-source", "subject");
    h.box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("track", {
          {"motion-progress", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("root")}).set("animation", "track 100ms linear both");
      layer.rule({id("subject")}).set({
          {"animation", "track 150ms linear 50ms both"},
          {"--spring-frequency", "16"},
      });
      return layer;
    }()));
    auto tick = [&](float ms) {
      h.box.update_time(ms);
      h.box.update();
    };
    tick(0);
    check_equal(motion::progress(*h.root), 0.f);
    h.widget->handle_event(Event::mouse_down(180, 20), *h.elem);
    const float half_page = 180 - h.elem->width() / 2;
    h.widget->handle_event(Event::mouse_move(half_page, 20), *h.elem);
    tick(16);
    check_equal(h.widget->motion_progress().value_or(-1.f), .25f);
    check_equal(motion::progress(*h.root), .5f);
    check_equal(motion::progress(*h.elem), 0.f);
    check_false(h.box.needs_animation_frame());
    h.widget->handle_event(Event::mouse_up(half_page, 20), *h.elem);
    tick(50);
    motion::Spring expected{.5, 0};
    expected.advance(.05, 0, 16, 1);
    check(std::abs(motion::progress(*h.root) - (1 - expected.position)) < .0001);
    tick(1000);
    check_equal(motion::progress(*h.root), 1.f);
    check(std::abs(motion::progress(*h.elem) - 1.f / 3) < .0001f);
    h.root->set_attribute("data-motion-source", "missing");
    tick(0);
    check_equal(motion::progress(*h.root), 0.f);
    check_equal(motion::progress(*h.elem), 0.f);
    h.root->set_attribute("data-motion-source", "subject");
    tick(0);
    check_equal(motion::progress(*h.root), 1.f);
    check(h.box.take_animation_events().empty());
    check_false(h.box.needs_animation_frame());
  }

  it("uses a bounded CSS spring and preserves velocity on a sheet release") {
    WidgetHarness<BottomSheetWidget> h("bottom-sheet", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
          {"--frequency", "14"},
      });
      layer.rule({id("subject")}).set({
          {"position", "absolute"},
          {"bottom", "0"},
          {"width", "100%"},
          {"--spring-frequency", "var(--frequency)"},
          {"--spring-damping", "0.7"},
      });
      return layer;
    }()), "20%,50%,80%");
    auto tick = [&](float ms) {
      h.box.update_time(ms);
      h.box.update();
    };
    tick(0);
    auto config = motion::spring_config(h.elem->computed_style());
    check_equal(config.frequency, 14.);
    check_equal(config.damping, .7);
    auto at = [&] { return *h.widget->motion_progress(); };
    check_equal(at(), .5f);
    check(h.widget->handle_event(Event::mouse_down(160, 115), *h.elem));
    tick(20);
    h.widget->handle_event(Event::mouse_move(160, 105), *h.elem);
    tick(16); // A repeated release coordinate must not erase the velocity.
    h.widget->handle_event(Event::mouse_up(160, 105), *h.elem);
    check_equal(h.widget->index(), 2);
    motion::Spring expected{110, 500};
    expected.advance(.02, 160, 14, .7);
    tick(20);
    check(std::abs(at() - (expected.position - 40) / 120) < .0001);
    for (int i = 0; i < 60; ++i) tick(20);
    check_equal(at(), 1.f);
    check_false(h.box.needs_animation_frame());
    h.elem->set_custom_property("--spring-frequency", "12px");
    h.elem->set_custom_property("--spring-damping", "nan");
    tick(0);
    config = motion::spring_config(h.elem->computed_style());
    check_equal(config.frequency, 26.);
    check_equal(config.damping, 1.);
    h.widget->snap(1);
    motion::set_reduced_motion(h.box, true);
    tick(0);
    check_equal(at(), .5f);
    check_false(h.box.needs_animation_frame());
  }

  it("keeps the current stop on cancellation and recomputes it on resize") {
    WidgetHarness<BottomSheetWidget> h("bottom-sheet", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"position", "absolute"},
          {"bottom", "0"},
          {"width", "100%"},
      });
      return layer;
    }()), "20%,50%,80%");
    h.box.update_time(16);
    h.box.update();
    check_equal(h.elem->height(), 100.f);
    check(!h.widget->handle_event(Event::mouse_down(160, 160), *h.elem));
    check(h.widget->handle_event(Event::mouse_down(160, 115), *h.elem));
    h.widget->handle_event(Event::mouse_move(160, 32), *h.elem);
    h.box.set_focus(nullptr);
    check(!h.widget->wants_mouse_capture());
    check_equal(h.widget->index(), 1);
    motion::set_reduced_motion(h.box, true);
    h.box.update_time(16);
    h.box.update();
    check_equal(h.elem->height(), 100.f);
    h.widget->snap(2);
    h.box.update();
    check_equal(h.elem->height(), 160.f);
    h.box.set_viewport(400, 500);
    h.box.update_time(16);
    h.box.update();
    check_equal(h.elem->height(), 400.f);
    check(!h.widget->needs_frame_update(*h.elem));
  }

  it("rolls only changed digits and stops requesting frames at rest") {
    WidgetHarness<NumberFlowWidget> h("number-flow", kInputCss, 200.f);
    RecordingRenderer backend;
    Renderer renderer(&backend);
    backend.begin_frame(320.f, 200.f, 1.f);
    h.elem->set_text("1,240");
    h.box.update_time(0);
    check(!h.widget->needs_frame_update(*h.elem));
    h.elem->set_text("1,250");
    h.box.update_time(50);
    check(h.box.needs_animation_frame());
    render_widget(*h.widget, *h.elem, renderer);
    check_equal(backend.texts.size(), std::size_t(6));
    check_equal(backend.texts[1].text, std::string(","));
    check_equal(backend.texts[3].text, std::string("4"));
    check_equal(backend.texts[4].text, std::string("5"));
    check(backend.texts[3].y < backend.texts[4].y);
    h.box.update_time(180);
    check(!h.box.needs_animation_frame());
    motion::set_reduced_motion(h.box, true);
    h.elem->set_text("1,000");
    h.box.update_time(1);
    check(!h.widget->needs_frame_update(*h.elem));
  }
}

spec("InputWidget and TextAreaWidget share the clipboard round-trip contract") {
  it("preserves InputWidget text and selection on clipboard failure or empty paste") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_clipboard_failure_preserves_text(harness);
  }
  it("preserves TextAreaWidget text and selection on clipboard failure or empty paste") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_clipboard_failure_preserves_text(harness);
  }
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    check(harness.widget->wants_text_input());
    require_clipboard_roundtrip_contract(*harness.widget, *harness.elem,
                                         u8"héllo 世界");
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    check(harness.widget->wants_text_input());
    require_clipboard_roundtrip_contract(*harness.widget, *harness.elem, "hello");
  }
}

spec("InputWidget and TextAreaWidget share the Ctrl+A/C/X/V shortcut entry contract") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_shortcut_entry_clipboard_contract(harness);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_shortcut_entry_clipboard_contract(harness);
  }
}

spec("InputWidget and TextAreaWidget keep composition separate from committed text") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_composition_contract(*harness.widget, *harness.elem);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_composition_contract(*harness.widget, *harness.elem);
  }
}

spec("InputWidget and TextAreaWidget expose a stable first-line caret contract") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_caret_advances_with_text(*harness.widget, *harness.elem, 1.0f);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_caret_advances_with_text(*harness.widget, *harness.elem, 2.0f);
  }
}

spec("TextAreaWidget caret moves to the next line after Enter") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("ab"), *harness.elem));

    float x_before = 0.0f;
    float y_before = 0.0f;
    float w_before = 0.0f;
    float h_before = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_before, y_before, w_before, h_before);

    check(harness.widget->handle_event(Event::key_down(KeyCode::Enter), *harness.elem));

    float x_after = 0.0f;
    float y_after = 0.0f;
    float w_after = 0.0f;
    float h_after = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_after, y_after, w_after, h_after);

    check(x_after < x_before);
    check(y_after > y_before);
    check(approx_eq(w_after, w_before, 0.001f));
    check(approx_eq(h_after, h_before, 0.001f));
  }
}

spec("TextAreaWidget clears selection on plain navigation after select-all") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
    check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));

    check(harness.widget->handle_event(Event::key_down(KeyCode::Left), *harness.elem));
    check(harness.widget->cursor_position() == 4);

    check(harness.widget->handle_event(Event::text_input("x"), *harness.elem));
    check(harness.widget->text() == "hellxo");
  }
}

spec("TextAreaWidget extends selection with shift-navigation and replaces it on text input") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));

    check(harness.widget->cursor_position() == 3);

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "helX");
  }
}

spec("TextAreaWidget shrinks an anchored shift-selection when navigation reverses") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Right, static_cast<int>(KeyMod::Shift)), *harness.elem));

    check(harness.widget->cursor_position() == 4);

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "hellX");
  }
}

spec("TextAreaWidget mouse drag selection is replaced by text input") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float padding_left = 8.0f;
    const float padding_top = 6.0f;
    const float char_width = 12.0f;
    const float y = base_y + padding_top + 10.0f;

    check(harness.widget->handle_event(
        Event::mouse_down(base_x + padding_left + char_width * 1.1f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_move(base_x + padding_left + char_width * 4.1f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_up(base_x + padding_left + char_width * 4.1f, y), *harness.elem));

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "hXo");
  }
}

spec("TextAreaWidget extends a mouse-drag selection with shift-navigation") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float padding_left = 8.0f;
    const float padding_top = 6.0f;
    const float text_end_x =
        padding_left + textarea_expected_width(*harness.elem, "hello");
    const float selection_start_x =
        padding_left + textarea_expected_width(*harness.elem, "hel") + 1.0f;
    const float y = base_y + padding_top + 10.0f;

    check(harness.widget->handle_event(
        Event::mouse_down(base_x + text_end_x + 2.0f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_move(base_x + selection_start_x, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_up(base_x + selection_start_x, y), *harness.elem));

    check(harness.widget->cursor_position() == 3);

    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->cursor_position() == 2);

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "heX");
  }
}

spec("InputWidget extends selection with shift-navigation and replaces it on text input") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", kInputCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));

    check(harness.widget->cursor_pos() == 3);
    check(harness.widget->selected_text() == "lo");

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "helX");
  }
}

spec("InputWidget shrinks an anchored shift-selection when navigation reverses") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", kInputCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Right, static_cast<int>(KeyMod::Shift)), *harness.elem));

    check(harness.widget->cursor_pos() == 4);
    check(harness.widget->selected_text() == "o");

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "hellX");
  }
}

spec("InputWidget keeps mouse-drag selection anchored across shift-navigation") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", kInputCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float padding_left = 8.0f;
    const float text_end_x =
        padding_left + input_expected_width(*harness.elem, "hello");
    const float selection_start_x =
        padding_left + input_expected_width(*harness.elem, "hel") + 1.0f;
    const float y = base_y + harness.elem->height() * 0.5f;

    check(harness.widget->handle_event(
        Event::mouse_down(base_x + text_end_x + 2.0f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_move(base_x + selection_start_x, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_up(base_x + selection_start_x, y), *harness.elem));

    check(harness.widget->cursor_pos() == 3);
    check(harness.widget->selected_text() == "lo");

    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Left, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->cursor_pos() == 2);
    check(harness.widget->selected_text() == "llo");

    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Right, static_cast<int>(KeyMod::Shift)), *harness.elem));
    check(harness.widget->cursor_pos() == 3);
    check(harness.widget->selected_text() == "lo");

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "helX");
  }
}

spec("InputWidget mouse drag selection is replaced by text input") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", kInputCss);

    check(harness.widget->handle_event(Event::text_input("hello"), *harness.elem));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float padding_left = 8.0f;
    const float char_width = 12.0f;
    const float y = base_y + harness.elem->height() * 0.5f;

    check(harness.widget->handle_event(
        Event::mouse_down(base_x + padding_left + char_width * 1.1f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_move(base_x + padding_left + char_width * 4.1f, y), *harness.elem));
    check(harness.widget->handle_event(
        Event::mouse_up(base_x + padding_left + char_width * 4.1f, y), *harness.elem));

    check(harness.widget->selected_text() == "ell");

    check(harness.widget->handle_event(Event::text_input("X"), *harness.elem));
    check(harness.widget->text() == "hXo");
  }
}

spec("InputWidget and TextAreaWidget share focus-out, composition cleanup, and caret blink semantics") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_focus_out_composition_cleanup_and_blink_contract(harness, 500.0f);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_focus_out_composition_cleanup_and_blink_contract(harness, 530.0f);
  }
}

spec("InputWidget and TextAreaWidget share change-callback semantics for edit operations") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_change_callback_contract(harness);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_change_callback_contract(harness);
  }
}

spec("InputWidget and TextAreaWidget delete selected text with consistent callback and caret semantics") {
  it("InputWidget Backspace") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_selection_delete_contract(harness, KeyCode::Backspace);
  }

  it("InputWidget Delete") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_selection_delete_contract(harness, KeyCode::Delete);
  }

  it("TextAreaWidget Backspace") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_selection_delete_contract(harness, KeyCode::Backspace);
  }

  it("TextAreaWidget Delete") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_selection_delete_contract(harness, KeyCode::Delete);
  }
}

spec("InputWidget and TextAreaWidget share Ctrl+A replacement semantics") {
  it("InputWidget") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_select_all_replacement_contract(harness);
  }

  it("TextAreaWidget") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_select_all_replacement_contract(harness);
  }
}

spec("Editable controls measure and hit-test complete emoji clusters") {
  it("uses the single-line font for caret, mouse, deletion and selection") {
    check_emoji_editing<InputWidget>("input",kInputCss);
  }
  it("uses the multiline font for caret, mouse, deletion and selection") {
    check_emoji_editing<TextAreaWidget>("div",kTextAreaCss);
  }
  it("converts visual indices to source byte boundaries, including in masked fields") {
    for (bool masked : {false,true}) {
      WidgetHarness<InputWidget> h("input",kInputCss);
      h.widget->set_password(masked);
      h.widget->set_text("👩🏽‍💻🇸🇬B");
      h.widget->set_cursor_pos(2);
      check_equal(h.widget->cursor_pos(),std::size_t{2});
      check(h.widget->handle_event(Event::key_down(KeyCode::Left,static_cast<int>(KeyMod::Shift)),*h.elem));
      check_equal(h.widget->cursor_pos(),std::size_t{1});
      RecordingRenderer backend;
      Renderer renderer(&backend);
      render_widget(*h.widget,*h.elem,renderer);
      check(h.widget->handle_event(Event::text_input("x"),*h.elem));
      check_equal(h.widget->text(),std::string("👩🏽‍💻xB"));
    }
  }
  it("snaps a multiline selection inside a joined cluster to its first byte") {
    WidgetHarness<TextAreaWidget> h("div",kTextAreaCss);
    h.widget->set_text("A👩🏽‍💻B");
    h.widget->set_cursor_position(5);
    check_equal(h.widget->cursor_position(),1);
    check(h.widget->handle_event(Event::key_down(KeyCode::Delete),*h.elem));
    check_equal(h.widget->text(),std::string("AB"));
  }
}

spec("InputWidget supports shared undo redo shortcut entry semantics") {
  it("runs") {
    require_input_undo_redo_shortcut_contract();
  }
}

spec("TextAreaWidget supports undo redo shortcut entry semantics") {
  it("runs") {
    require_textarea_undo_redo_shortcut_contract();
  }
}

spec("TextAreaWidget undo redo covers Enter edits") {
  it("runs") {
    require_textarea_undo_redo_enter_contract();
  }
}

spec("TextAreaWidget undo redo covers mouse drag delete edits") {
  it("runs") {
    require_textarea_undo_redo_mouse_delete_contract();
  }
}

spec("TextAreaWidget undo redo covers paste edits") {
  it("runs") {
    require_textarea_undo_redo_paste_contract();
  }
}

spec("InputWidget and TextAreaWidget share selected-delete semantics") {
  it("InputWidget Backspace") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_selected_delete_contract(
        harness, [](const InputWidget& widget) { return static_cast<int>(widget.cursor_pos()); },
        KeyCode::Backspace);
  }

  it("InputWidget Delete") {
    WidgetHarness<InputWidget> harness("input", kInputCss);
    require_selected_delete_contract(
        harness, [](const InputWidget& widget) { return static_cast<int>(widget.cursor_pos()); },
        KeyCode::Delete);
  }

  it("TextAreaWidget Backspace") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_selected_delete_contract(
        harness, [](const TextAreaWidget& widget) { return widget.cursor_position(); },
        KeyCode::Backspace);
  }

  it("TextAreaWidget Delete") {
    WidgetHarness<TextAreaWidget> harness("div", kTextAreaCss);
    require_selected_delete_contract(
        harness, [](const TextAreaWidget& widget) { return widget.cursor_position(); },
        KeyCode::Delete);
  }
}

spec("TextAreaWidget collapses selection on non-shift navigation before text input") {
  it("runs") {
    require_textarea_navigation_clears_selection_before_text_input();
  }
}

spec("InputWidget collapses selection on non-shift navigation before text input") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", kInputCss);

    check(harness.widget->handle_event(Event::text_input("ab"), *harness.elem));
    check(harness.widget->handle_event(ctrl_key(KeyCode::A), *harness.elem));
    check(harness.widget->handle_event(Event::key_down(KeyCode::End), *harness.elem));
    check(harness.widget->handle_event(Event::text_input("x"), *harness.elem));

    check(harness.widget->text() == "abx");
  }
}

spec("InputWidget rtl caret and mouse hit testing use the right edge as logical start") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "40px"},
          {"padding", "6px 8px"},
          {"font-size", "20px"},
          {"direction", "rtl"},
      });
      return layer;
    }()));

    harness.widget->set_text("abcd");

    float y0 = 0.0f;
    float w0 = 0.0f;
    float h0 = 0.0f;
    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float y = base_y + 20.0f;
    check(harness.widget->handle_event(Event::mouse_down(base_x + 231.0f, y), *harness.elem));

    float x_right = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_right, y0, w0, h0);

    check(harness.widget->handle_event(Event::mouse_down(base_x + 185.0f, y), *harness.elem));

    float x_left = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_left, y0, w0, h0);
    check(x_left < x_right);
  }
}

spec("InputWidget letter spacing keeps emoji caret, hit testing, selection, and composition geometry aligned") {
  it("runs") {
    WidgetHarness<InputWidget> harness("input", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "40px"},
          {"padding", "6px 8px"},
          {"font-size", "20px"},
          {"letter-spacing", "6px"},
      });
      return layer;
    }()));

    RecordingRenderer backend;
    Renderer renderer(&backend);

    harness.widget->set_text("a🙂b");
    harness.widget->set_cursor_pos(0);

    float x0 = 0.0f;
    float y0 = 0.0f;
    float w0 = 0.0f;
    float h0 = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x0, y0, w0, h0);

    check(harness.widget->handle_event(Event::key_down(KeyCode::Right), *harness.elem));
    float x_after_a = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_after_a, y0, w0, h0);

    check(harness.widget->handle_event(Event::key_down(KeyCode::Right), *harness.elem));
    float x_after_emoji = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_after_emoji, y0, w0, h0);

    check(approx_eq(x_after_a - x0, input_expected_width(*harness.elem, "a"), 0.001f));
    check(approx_eq(x_after_emoji - x0, input_expected_width(*harness.elem, "a🙂"), 0.001f));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float hit_y = base_y + 20.0f;
    const float hit_x =
        base_x + x_after_a + (x_after_emoji - x_after_a) * 0.75f;
    check(harness.widget->handle_event(Event::mouse_down(hit_x, hit_y), *harness.elem));
    check(harness.widget->handle_event(Event::mouse_up(hit_x, hit_y), *harness.elem));

    float x_hit = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_hit, y0, w0, h0);
    check(approx_eq(x_hit, x_after_emoji, 0.001f));

    harness.widget->set_cursor_pos(1);
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Right, static_cast<int>(KeyMod::Shift)),
        *harness.elem));

    backend.begin_frame(320.0f, 200.0f, 1.0f);
    render_widget(*harness.widget, *harness.elem, renderer);
    check(std::any_of(
        backend.rects.begin(), backend.rects.end(),
        [&](const DrawRectCall& call) {
          return approx_eq(call.x, x_after_a, 0.001f) &&
                 approx_eq(call.w, x_after_emoji - x_after_a, 0.001f);
        }));

    harness.widget->set_cursor_pos(1);
    check(harness.widget->handle_event(Event::composition_start(), *harness.elem));
    check(harness.widget->handle_event(Event::composition_update("🙂b"), *harness.elem));

    backend.begin_frame(320.0f, 200.0f, 1.0f);
    render_widget(*harness.widget, *harness.elem, renderer);
    check(std::any_of(
        backend.texts.begin(), backend.texts.end(),
        [](const TextCall& call) { return call.text == "🙂"; }));
    check(std::any_of(
        backend.texts.begin(), backend.texts.end(),
        [](const TextCall& call) { return call.text == "b"; }));
    check(std::any_of(
        backend.rects.begin(), backend.rects.end(),
        [&](const DrawRectCall& call) {
          return approx_eq(call.x, x_after_a, 0.001f) &&
                 approx_eq(call.h, 1.0f, 0.001f) &&
                 approx_eq(call.w, input_expected_width(*harness.elem, "🙂b"),
                           0.001f);
        }));
  }
}

spec("TextAreaWidget rtl caret and mouse hit testing use the right edge as logical start") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "120px"},
          {"padding", "6px 8px"},
          {"font-size", "20px"},
          {"direction", "rtl"},
      });
      return layer;
    }()));

    harness.widget->set_text("abcd");

    float y0 = 0.0f;
    float w0 = 0.0f;
    float h0 = 0.0f;
    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float y = base_y + 16.0f;
    check(harness.widget->handle_event(Event::mouse_down(base_x + 231.0f, y), *harness.elem));

    float x_right = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_right, y0, w0, h0);

    check(harness.widget->handle_event(Event::mouse_down(base_x + 185.0f, y), *harness.elem));

    float x_left = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_left, y0, w0, h0);
    check(x_left < x_right);
  }
}

spec("TextAreaWidget letter spacing keeps emoji caret, hit testing, selection, and composition geometry aligned") {
  it("runs") {
    WidgetHarness<TextAreaWidget> harness("div", ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("subject")}).set({
          {"width", "240px"},
          {"height", "120px"},
          {"padding", "6px 8px"},
          {"font-size", "20px"},
          {"letter-spacing", "6px"},
      });
      return layer;
    }()));

    RecordingRenderer backend;
    Renderer renderer(&backend);

    harness.widget->set_text("a🙂b\nz");
    harness.widget->set_cursor_position(0);

    float x0 = 0.0f;
    float y0 = 0.0f;
    float w0 = 0.0f;
    float h0 = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x0, y0, w0, h0);

    check(harness.widget->handle_event(Event::key_down(KeyCode::Right), *harness.elem));
    float x_after_a = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_after_a, y0, w0, h0);

    check(harness.widget->handle_event(Event::key_down(KeyCode::Right), *harness.elem));
    float x_after_emoji = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_after_emoji, y0, w0, h0);

    check(approx_eq(x_after_a - x0, textarea_expected_width(*harness.elem, "a"), 0.001f));
    check(approx_eq(x_after_emoji - x0, textarea_expected_width(*harness.elem, "a🙂"), 0.001f));

    const float base_x = harness.elem->absolute_x();
    const float base_y = harness.elem->absolute_y();
    const float hit_y = base_y + 16.0f;
    const float hit_x =
        base_x + x_after_a + (x_after_emoji - x_after_a) * 0.75f;
    check(harness.widget->handle_event(Event::mouse_down(hit_x, hit_y), *harness.elem));
    check(harness.widget->handle_event(Event::mouse_up(hit_x, hit_y), *harness.elem));

    float x_hit = 0.0f;
    harness.widget->get_caret_rect(*harness.elem, x_hit, y0, w0, h0);
    check(approx_eq(x_hit, x_after_emoji, 0.001f));

    harness.widget->set_cursor_position(1);
    check(harness.widget->handle_event(
        Event::key_down(KeyCode::Right, static_cast<int>(KeyMod::Shift)),
        *harness.elem));

    backend.begin_frame(320.0f, 200.0f, 1.0f);
    render_widget(*harness.widget, *harness.elem, renderer);
    check(std::any_of(
        backend.rects.begin(), backend.rects.end(),
        [&](const DrawRectCall& call) {
          return approx_eq(call.x, x_after_a, 0.001f) &&
                 approx_eq(call.w, x_after_emoji - x_after_a, 0.001f);
        }));

    harness.widget->set_cursor_position(1);
    check(harness.widget->handle_event(Event::composition_start(), *harness.elem));
    check(harness.widget->handle_event(Event::composition_update("🙂b"), *harness.elem));

    backend.begin_frame(320.0f, 200.0f, 1.0f);
    render_widget(*harness.widget, *harness.elem, renderer);
    check(std::any_of(
        backend.texts.begin(), backend.texts.end(),
        [](const TextCall& call) { return call.text == "🙂"; }));
    check(std::any_of(
        backend.texts.begin(), backend.texts.end(),
        [](const TextCall& call) { return call.text == "b"; }));
    check(std::any_of(
        backend.rects.begin(), backend.rects.end(),
        [&](const DrawRectCall& call) {
          return approx_eq(call.x, x_after_a, 0.001f) &&
                 approx_eq(call.h, 2.0f, 0.001f) &&
                 approx_eq(call.w, textarea_expected_width(*harness.elem, "🙂b"),
                           0.001f);
        }));
  }
}
