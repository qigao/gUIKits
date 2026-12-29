#pragma once

#include <gUIkits/interaction/swipe_reveal.h>
#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/fling.h>
#include "app.h"
#ifdef GUIKITS_TURBO_AUDIO
#include <gUIkits/mobile/voice.h>
#endif

#include <gUIkits/interaction/bottom_sheet.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>

#include <array>
#include <functional>
#include <optional>
#include <unordered_map>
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
  std::function<void()> save_preferences;
  std::function<void()> invalidate;
};

using Color = gUIkits::Color;
Color color(unsigned rgb, float alpha = 1);

class View {
public:
  View(Chat &chat, Controls controls);
  void paint(float width, float height, gUIkits::RenderCommandList &commands);
  bool input(const gUIkits::Event &event);

  void cancel_pointer();
  gUIkits::mobile::Attachments attachments;
  void cancel_voice();
#ifdef GUIKITS_TURBO_AUDIO
  gUIkits::mobile::Voice voice;
  void poll_voice();
  std::unordered_map<std::string, gUIkits::mobile::Voice::Clip> clips;
  std::string playing;
  bool finalizing = false;
#endif
  bool long_press();
  bool take_swipe_feedback();
  bool settling_row() const { return reveal_.settling(); }
  bool advance_row(float ms, bool reduced);
  void dismiss_row();
  bool scrolling() const { return fling_.running(); }
  bool advance_scroll(float ms, bool reduced);
  void send(Json attachment = nullptr);
  void submit_poll();
  bool sheet_active() const;
  bool sheet_animating() const { return sheet_.needs_frame(); }
  bool advance_sheet(float ms, bool reduced);
  void dismiss_popup();
  void focus_poll(Field field);
  void note_poll_focus(Field field);
  bool can_back() const;
  bool can_preview_back() const;
  bool begin_back();
  bool advance_back(double seconds, bool reduced);
  float back_offset() const { return back_offset_; }
  bool mobile_interactions = false;
  PageLayer thread_layer, backdrop_layer;
  // Content changes refresh the conversation immediately. Keep the list
  // stationary under a live gesture, then discard it before the next one.
  void invalidate_content();
  void discard_pages();
  float toast_offset = 0;
  bool compact() const { return compact_; }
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
#if defined(TELEMOJI_MOBILE) && !defined(__ANDROID__)
  struct IconShape {
    enum class Kind { Path, Circle, Rectangle };
    Kind kind;
    std::string path;
    Rect bounds;
    float radius = 0;
  };
  std::unordered_map<std::string, std::vector<IconShape>> icons_;
#endif

  Chat &chat_;
  Controls controls_;
  struct Draft {
    std::string composer;
    std::array<std::string, Option4 - Question + 1> poll;
    int options = 2;
  };
  std::vector<Draft> drafts_;
  gUIkits::RenderCommandList *out_ = nullptr;
  std::vector<Action> actions_;
  std::vector<std::pair<Rect, std::string>> message_regions_;
  std::vector<std::pair<Rect, int>> chat_rows_;
  static constexpr float action_width = 72;
  gUIkits::interaction::SwipeReveal reveal_{action_width * 2};
  int active_row_ = -1, pressed_row_ = -1;
  bool row_menu_ = false, swiping_ = false, swipe_feedback_ = false;
  float down_x_ = 0, down_y_ = 0;
  void paint_row_actions();
  void toggle_pinned(int index);
  void toggle_unread(int index);
  int row_at(float x, float y) const;
  std::array<Rect, FieldCount> fields_{};
  Rect window_, sidebar_, conversation_, timeline_, list_, emoji_list_;
  Rect profile_, chat_menu_, emoji_button_, attach_button_;
  Rect settings_body_;
  gUIkits::interaction::BottomSheet sheet_;
  Rect sheet_bounds_;
  bool accept_attachment(const AttachmentRequest &request, const AttachmentResult &result,
                         const std::string &reply);
  void request_attachment(AttachmentRequest::Kind kind, int id = 0);
  Field poll_field_ = Question;
  Rect sheet_panel(float height, const char *title);
  void mobile_poll();
  bool valid_poll() const;
  Rect hit_clip_{};
  float mouse_x_ = -1, mouse_y_ = -1;
  float max_scroll_ = 0, list_max_ = 0, emoji_max_ = 0;
  float settings_scroll_ = 0, settings_max_ = 0;
  enum class ScrollTarget { None, Chats, Thread, Emoji, Settings };
  ScrollTarget scroll_target(float x, float y) const;
  bool scroll_by(ScrollTarget target, float dy);
  ScrollTarget target_ = ScrollTarget::None;
  gUIkits::motion::DragVelocity velocity_;
  gUIkits::motion::Fling fling_;
  float drag_y_ = 0;
  bool pressed_ = false;
  bool compact_ = false, touch_dragged_ = false;
  int focus_index_ = -1;
  bool restore_settings_focus_ = false;
  std::string hovered_message_;

  Color surface_, muted_bg_, line_, ink_, muted_, faint_, blue_, pale_, wallpaper_;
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
  void popover(Rect r, std::string label, float radius = 16);
  void pill(std::string_view label, Rect r, Color fill, Color ink, float size = 11);
  void menu_row(Rect r, std::string_view icon, std::string title, std::function<void()> apply,
                Color ink, std::string_view description = {});
  void toggle(Popup popup);
  void choose(int index);
  void return_to_chats();
  void finish_return();
  void paint_backdrop();
  bool stale_backdrop_ = false;
  float back_offset_ = 0;
  Rect list_avatar_, header_avatar_;
  float avatar_progress() const;
  std::optional<gUIkits::RenderCommandList> backdrop_, thread_commands_;
  std::array<Rect, FieldCount> thread_fields_{};
  float title_right_ = 0;
  void paint_thread();
  void thread_title();
  void toggle_message_search();
  void cancel_edit();
  void insert(std::string emoji);
  void side(bool preview = false);
  void open_settings();
  void close_settings();
  void show_settings();
  void reveal_settings_action();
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
