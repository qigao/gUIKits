#include <gUIkits/core/presentation.h>
#include <gUIkits/motion/frame_clock.h>
#include <gUIkits/motion/spring.h>
#include "application.hpp"
#include <utility>

namespace telemoji {

struct App::Impl {
  Impl(Json data, fs::path file) : chat(std::move(data)), preferences_file(std::move(file)) {
    load_preferences(preferences_file, chat);
  }
  Chat chat;
  gUIkits::motion::FrameClock clock;
  gUIkits::motion::Spring toast;
  Clock::time_point last_toast{};
  bool animating_toast = false;
  fs::path preferences_file;
  HostView *ui = nullptr;
  std::unique_ptr<HostView> display;
};

App::App(Json data, fs::path preferences_file)
    : impl_(std::make_unique<Impl>(std::move(data), std::move(preferences_file))) {}
App::~App() = default;

DesktopApplicationBuilder App::builder() { return make_builder(impl_->ui); }

void App::attach(Box &box, PageLayer thread, PageLayer backdrop) {
  register_fonts(box);
  impl_->display = std::make_unique<HostView>(impl_->chat, box, impl_->preferences_file);
  impl_->ui = impl_->display.get();
  impl_->ui->view.mobile_interactions = true;
  impl_->ui->view.thread_layer = std::move(thread);
  impl_->ui->view.backdrop_layer = std::move(backdrop);
  bind_shortcuts(box, impl_->chat, *impl_->ui);
}

void App::advance(Box &box, double timestamp, bool resumed, bool reduced) {
  if (resumed) impl_->clock.reset();
  gUIkits::motion::set_reduced_motion(box, reduced);
  const float ms = impl_->clock.tick(timestamp);
  box.update_time(ms);
#ifdef GUIKITS_TURBO_AUDIO
  impl_->ui->view.poll_voice();
#endif
  impl_->ui->advance(Clock::now());
  auto& state = *impl_;
  const bool scrolled = state.ui->view.advance_scroll(ms, reduced || resumed);
  const bool sheet = state.ui->view.advance_sheet(ms, reduced || resumed);
  if (state.ui->view.advance_row(ms, reduced || resumed) || scrolled || sheet) state.ui->invalidate();
  state.ui->advance_navigation(ms / 1000.0, reduced);
  if (reduced || state.chat.toast.empty()) {
    state.animating_toast = false;
    state.toast = {};
  } else if (state.last_toast != state.chat.toast_until) {
    state.toast = {14, 0};
    state.animating_toast = true;
  } else if (state.animating_toast) {
    state.toast.advance(ms / 1000.0, 0);
    if (std::abs(state.toast.position) < 0.05 && std::abs(state.toast.velocity) < 1) {
      state.toast = {};
      state.animating_toast = false;
    }
  }
  state.last_toast = state.chat.toast_until;
  if (state.ui->view.toast_offset != static_cast<float>(state.toast.position)) {
    state.ui->view.toast_offset = static_cast<float>(state.toast.position);
    state.ui->invalidate();
  }
}
int App::next_wake_ms(Box &box) const {
  if (impl_->animating_toast || impl_->ui->view.scrolling() ||
      impl_->ui->view.settling_row() || impl_->ui->view.sheet_animating() ||
      impl_->chat.pages.needs_frame() ||
      box.is_dirty() || box.needs_animation_frame()) return 0;
  if (focused_field() < 0) impl_->clock.reset();
  int due = impl_->chat.next_wake_ms(Clock::now());
#ifdef GUIKITS_TURBO_AUDIO
  auto &view = impl_->ui->view;
  if (view.voice.running() && (!view.voice.full() || view.finalizing) &&
      (due < 0 || due > 60)) due = 60;
#endif
  // A focused gUIkits input still advances its caret blink clock.
  return focused_field() >= 0 && (due < 0 || due > 90) ? 90 : due;
}
void App::sync_fields() { impl_->ui->sync_fields(); }
bool App::poll_has_next() const { return impl_->ui && impl_->ui->poll_has_next(); }
bool App::poll_return() { return impl_->ui && impl_->ui->poll_return(); }
int App::focused_field() const { return impl_->ui->focused_field(); }
std::string App::field_text(Field field) const { return impl_->ui->field_text(field); }
void App::edit_field(Field field, std::string text, int cursor) {
  impl_->ui->edit_field(field, std::move(text), cursor);
}

gUIkits::mobile::Attachments &App::attachments() { return impl_->ui->view.attachments; }

std::string App::take_copy() { return std::exchange(impl_->ui->pending_copy, {}); }

int App::audio_token() const {
#ifdef GUIKITS_TURBO_AUDIO
  if (impl_->ui && !impl_->ui->view.voice.full()) return impl_->ui->view.voice.token();
#endif
  return 0;
}

void App::audio_access(int token, bool granted) {
#ifdef GUIKITS_TURBO_AUDIO
  if (!token || token != audio_token()) return;
  auto &view = impl_->ui->view;
  if (granted) view.voice.authorize(token, true);
  if (!granted || !view.voice.running()) {
    view.cancel_voice();
    impl_->chat.notify(token > 0 ? "Microphone unavailable" : "Playback unavailable", "!");
  }
  impl_->ui->invalidate();
#endif
}

bool App::long_press() {
  if (!impl_->ui || !impl_->ui->view.long_press()) return false;
  impl_->ui->invalidate();
  return true;
}

bool App::take_swipe_feedback() {
  return impl_->ui && impl_->ui->view.take_swipe_feedback();
}

bool App::can_back() const { return impl_->ui && impl_->ui->view.can_back(); }
bool App::can_preview_back() const { return impl_->ui && impl_->ui->view.can_preview_back(); }
bool App::begin_back() { return impl_->ui && impl_->ui->view.begin_back(); }
void App::update_back(float progress) { impl_->chat.pages.update_back(progress); }
bool App::release_back(bool commit) { return impl_->chat.pages.release_back(commit); }

void App::discard_pages() {
  if (impl_->ui) impl_->ui->view.discard_pages();
}

void App::suspend_input() {
  if (!impl_->ui) return;
#ifdef GUIKITS_TURBO_AUDIO
  if (!impl_->ui->view.voice.waiting()) impl_->ui->view.cancel_voice();
#endif
  impl_->ui->view.cancel_pointer();
  impl_->ui->view.dismiss_row();
  impl_->ui->view.advance_sheet(0, true);
  // Android may resume with the same surface and its previous pixels.
  impl_->ui->invalidate();
  if (!impl_->chat.pages.busy()) return;
  release_back(false);
  impl_->ui->advance_navigation(0, true);
}

bool App::back() {
  if (!can_back()) return false;
  if (can_preview_back() && (impl_->chat.pages.tracking() || begin_back()))
    return release_back(true);
  impl_->ui->view.input(Event::key_down(KeyCode::Escape));
  impl_->ui->invalidate();
  return true;
}

} // namespace telemoji
