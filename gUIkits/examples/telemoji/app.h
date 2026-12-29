#pragma once

#include "chat.h"
#include <gUIkits/application/application.h>
#include <gUIkits/mobile/attachments.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <filesystem>
#include <functional>

namespace telemoji {

using PageLayer = std::function<bool(const gUIkits::RenderCommandList&,
                                     float progress, bool fresh)>;

using gUIkits::mobile::AttachmentRequest;
using gUIkits::mobile::AttachmentResult;

// Native touch times are relative to touch-down, in milliseconds.
inline gUIkits::Event pointer_event(int phase, float x, float y, float elapsed_ms) {
  // Cancel releases capture outside the canvas with no release velocity.
  if (phase == 3) return gUIkits::Event::mouse_up(-1, -1);
  auto event = phase == 0 ? gUIkits::Event::mouse_down(x, y) :
               phase == 1 ? gUIkits::Event::mouse_move(x, y) : gUIkits::Event::mouse_up(x, y);
  event.timestamp_ms = elapsed_ms;
  return event;
}

// Android, iOS and desktop mount the same widget tree and chat model.
class App {
public:
  App(Json data, std::filesystem::path preferences_file);
  ~App();

  gUIkits::DesktopApplicationBuilder builder();
  void attach(gUIkits::Box &box, PageLayer thread = {}, PageLayer backdrop = {});
  void advance(gUIkits::Box &box, double timestamp, bool resumed, bool reduced);
  int next_wake_ms(gUIkits::Box &box) const;
  void sync_fields();
  int focused_field() const;
  bool poll_has_next() const;
  bool poll_return();
  std::string field_text(Field field) const;
  void edit_field(Field field, std::string text, int cursor);
  gUIkits::mobile::Attachments &attachments();
  int audio_token() const;
  void audio_access(int token, bool granted);
  std::string take_copy();
  bool long_press();
  bool take_swipe_feedback();
  bool can_back() const;
  bool can_preview_back() const;
  bool begin_back();
  void update_back(float progress);
  bool release_back(bool commit);
  void suspend_input();
  void discard_pages();
  bool back();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace telemoji
