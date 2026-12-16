#pragma once

#include "conference.h"

#include <gUIkits/event.h>
#include <gUIkits/render_command.h>

#include <array>
#include <functional>

namespace nexusrtc {

enum Field { Search, Guest, Destination, Message, FieldCount };

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  bool contains(float px, float py) const;
  Rect inset(float x_space, float y_space) const;
};

struct Controls {
  std::function<std::string(Field)> read;
  std::function<void(Field, std::string)> write;
  std::function<void(std::string_view, std::string)> copy;
  std::function<float(const std::string &, const char *, float, bool)> measure;
};

class View {
public:
  View(Conference &conference, Controls controls);
  void paint(float width, float height, gUIkits::RenderCommandList &commands, bool reduced_motion);
  bool input(const gUIkits::Event &event);
  void dial();
  void send_chat();
  void reset_scroll();
  void reset_roster_scroll();
  const auto &fields() const { return fields_; }

private:
  using Color = gUIkits::Color;
  struct Button {
    Rect area;
    std::string name;
    std::function<void()> activate;
  };

  Conference &room_;
  Controls controls_;
  gUIkits::RenderCommandList *out_ = nullptr;
  std::array<Rect, FieldCount> fields_{};
  std::vector<Button> buttons_;
  Rect window_, app_, stage_, side_, clip_, scroll_area_, audio_area_, filter_area_, modal_area_;
  float scroll_ = 0, max_scroll_ = 0, audio_scroll_ = 0, audio_max_ = 0;
  float filter_scroll_ = 0, filter_max_ = 0, modal_scroll_ = 0, modal_max_ = 0;
  float mouse_x_ = -1, mouse_y_ = -1, press_x_ = -1, press_y_ = -1, drag_x_ = -1, drag_y_ = -1;
  bool compact_ = false, overlay_ = false, show_sidebar_ = false, motion_ = true;
  bool dragging_ = false, pressed_ = false;
  std::string focused_, modal_trigger_;

  void shape(Rect r, Color fill, float radius = 0, Color stroke = {}, float line = 0);
  void gradient(Rect r, Color from, Color to, float radius);
  void circle(float x, float y, float radius, Color fill, Color stroke = {}, float line = 0);
  void symbol(std::string_view name, Rect r, Color stroke);
  float measure(std::string_view text, float size, bool bold = false, bool mono = false) const;
  void label(std::string_view text, Rect r, float size, Color ink, bool bold = false,
             bool center = false, bool mono = false);
  std::vector<std::string> wrap(std::string text, float size, float width) const;
  void paragraph(std::string text, Rect r, float size, Color ink, float leading);
  void button(Rect r, std::string label, std::function<void()> fn, Color fill, Color ink,
              Color border, float font = 11, bool mono = false, std::string name = {});
  void hit(Rect r, std::string name, std::function<void()> fn);
  void input_at(Field field, Rect r, bool mono = false);
  void clipping(Rect r, const std::function<void()> &paint);
  void scrollbar(Rect region, float offset, float max);
  void change_preview();
  void show(Dialog dialog);
  void tab(Tab tab);
  void header(const Gallery &gallery, Rect rect);
  void stage(const Gallery &gallery);
  float stage_toolbar(const Gallery &gallery, Rect area);
  void audio_ribbon(const Gallery &gallery, Rect r);
  void tile(const Participant *p, Rect r, bool primary = false);
  void dock(Rect rect);
  void sidebar(Rect rect);
  void roster(Rect r);
  void dial_out(Rect r);
  void chat(Rect r);
  void modal(const Gallery &gallery);
  void dial_in(Rect r);
  void scaling(const Gallery &gallery, Rect r);
};

} // namespace nexusrtc
