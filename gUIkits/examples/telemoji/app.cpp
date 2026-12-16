#include "application.hpp"

namespace telemoji {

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
