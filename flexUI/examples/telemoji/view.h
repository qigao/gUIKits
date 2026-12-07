#pragma once

#include "chat.h"

#include <flexUI/native_canvas_widget.h>
#include <flexUI/render_command.h>

#include <array>
#include <functional>
#include <vector>

namespace telemoji {

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  bool contains(float px, float py) const;
  Rect inset(float x_margin, float y_margin) const;
};

struct Controls {
  std::function<std::string(Field)> read;
  std::function<void(Field, std::string)> write;
  std::function<void(Field)> focus;
  std::function<void(std::string_view)> copy;
  std::function<float(const std::string &, float, bool, bool)> measure;
};

using Color = flexUI::Color;
Color color(unsigned rgb, float alpha = 1);

class View {
public:
  View(Chat &chat, Controls controls);
  void paint(float width, float height, flexUI::RenderCommandList &commands);
  bool input(const flexUI::Event &event);

  void send(Json attachment = nullptr);
  void submit_poll();
  const auto &fields() const { return fields_; }

private:
  struct Action {
    Rect area;
    std::string label;
    std::function<void()> apply;
  };
  struct MessageLayout {
    const Json *message;
    std::vector<std::string> lines;
    float width, height, tools, reactions;
    int jumbo;
    float row_height() const { return tools + height + reactions; }
  };

  Chat &chat_;
  Controls controls_;
  flexUI::RenderCommandList *out_ = nullptr;
  std::vector<Action> actions_;
  std::vector<std::pair<Rect, std::string>> message_regions_;
  std::array<Rect, FieldCount> fields_{};
  Rect window_, content_, sidebar_, conversation_, timeline_, list_, emoji_list_;
  Rect profile_, chat_menu_, emoji_button_, attach_button_;
  Rect hit_clip_{};
  float mouse_x_ = -1, mouse_y_ = -1;
  float max_scroll_ = 0, list_max_ = 0, emoji_max_ = 0;
  float drag_x_ = 0, drag_y_ = 0;
  bool dragging_ = false, pressed_ = false;
  bool mobile_ = false, frame_ = false, touch_dragged_ = false;
  int focus_index_ = -1;
  std::string hovered_message_;

  Color surface_, stage_, muted_bg_, line_, ink_, muted_, faint_, blue_, pale_, wallpaper_;
  void palette();
  void box(Rect r, Color fill, float radius = 0, Color stroke = {}, float border = 0);
  void gradient(Rect r, Color from, Color to, float radius);
  void shadow(Rect r, Color fill, float radius, Color stroke = {}, float depth = 2);
  void circle(float x, float y, float radius, Color fill);
  void glyph(std::string_view name, float x, float y, float size, Color stroke);
  void text(std::string_view label, float x, float y, float size, Color ink, bool bold = false);
  void centered(std::string_view label, Rect r, float size, Color ink, bool bold = false);
  void clipped(std::string_view label, Rect r, float size, Color ink, bool bold = false);
  void action(Rect r, std::string label, std::function<void()> apply);
  void button(Rect r, std::string_view icon, std::string label, Color ink,
              std::function<void()> apply, float size = 18);
  void avatar(const Json &entry, Rect r, bool dot = false, Color dot_border = {});
  void clip(Rect r);
  void unclip();
  bool hovered(Rect r) const;
  void card(Rect r);
  void pill(std::string_view label, Rect r, Color fill, Color ink, float size = 11);
  void menu_row(Rect r, std::string_view icon, std::string title, std::function<void()> apply,
                Color ink, std::string_view description = {});
  void toggle(Popup popup);
  void choose(int index);
  void insert(std::string emoji);
  void finish_voice();
  void bar();
  void frame();
  void side();
  void thread();
  float width_of(std::string_view text, float size, bool bold = false) const;
  std::vector<std::string> wrap(const std::string &text, float width, float size) const;
  void feed();
  MessageLayout measure(const Json &msg, float space) const;
  void draw_message(const MessageLayout &layout, Rect row);
  void draw_tools(const Json &msg, Rect r);
  void draw_attachment(const Json &msg, Rect r);
  void composer(Rect r);
  void popups();
  void status_popup();
  void chat_popup();
  void emoji_popup();
  void attachment_popup();
  void poll_popup();
  void call_popup();
};

} // namespace telemoji
