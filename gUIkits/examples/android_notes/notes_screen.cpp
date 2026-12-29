#include <gUIkits/components/registry.h>
#include <gUIkits/core/presentation.h>
#include "notes_screen.h"

#include <gUIkits/application_toad.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/components/markdown_widget.h>
#include <stdexcept>

namespace pocket_notes {

Screen::Screen(gUIkits::graphics::Renderer *renderer, const std::string &xml,
               const std::string &css, const std::string &script, std::string source,
               std::function<void()> wake)
    : preview_(gUIkits::runtime::compute_executor(), std::move(wake)) {
  gUIkits::ToadControllerOptions options;
  options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
  auto result = gUIkits::DesktopApplicationBuilder(renderer)
                    .widget_registry(gUIkits::components::standard_registry())
                    .xml_entry(xml)
                    .style_layer(gUIkits::daisyui_style_layer())
                    .css_entry(css)
                    .script(script, gUIkits::make_toad_desktop_module_factory(options), "pocket-notes")
                    .binding_input_string("status", "")
                    .binding_input_string("theme", "light")
                    .binding_input_number("saves", 0)
                    .binding_input_number("reminders", 0)
                    .build();
  if (!result) throw std::runtime_error(result.error.message + " " + result.error.ui_error.message);
  app_ = std::move(result.application);
  auto *page = box().get_by_id("page");
  auto *preview = box().get_by_id("preview");
  if (!page || !preview || !preview->widget_as<gUIkits::MarkdownWidget>() || !box().get_by_id("scroll"))
    throw std::runtime_error("Missing Pocket Notes screen elements");
  box().bindings().targets().bind_attribute(*page, "data-theme", "theme");
  if (source.empty()) status("Type Markdown below");
  else {
    queue_preview(std::move(source), "Live preview");
  }
}

Screen::~Screen() {
  preview_.close();
  app_->request_close();
  app_->shutdown();
}

void Screen::edit(std::string source) {
  queue_preview(std::move(source), "Unsaved changes");
}

void Screen::queue_preview(std::string source, const char *message) {
  using Markdown = gUIkits::MarkdownWidget;
  const bool oversized = source.size() >= Markdown::kMaxMarkdownBytes;
  if (oversized) std::string{}.swap(source);
  const auto admitted = preview_.submit([text = std::move(source)]() mutable {
    return Markdown::prepare(std::move(text));
  });
  if (admitted != gUIkits::runtime::Admission::Accepted) status("Preview busy");
  else if (oversized) status("Preview limit reached");
  else status(message);
}

void Screen::set_active(bool active) {
  if (!active) {
    clock_.reset();
    fling_.stop();
  }
  active_ = active;
  if (preview_.set_active(active) != gUIkits::runtime::Admission::Accepted)
    status("Preview busy");
  if (active) box().invalidate();
}

void Screen::status(std::string message) {
  auto& inputs = box().bindings().inputs();
  if (inputs.string("status") == message) return;
  inputs.set_string("status", std::move(message));
  box().invalidate();
}

void Screen::fling(float velocity) {
  if (active_ && !box().media_environment().prefers_reduced_motion) fling_.start(velocity);
}

void Screen::scroll(float distance) {
  fling_.stop();
  if (box().get_by_id("scroll")->scroll_by(0, distance)) box().invalidate();
}

Screen::Action Screen::tap(float x, float y) {
  fling_.stop();
  auto &inputs = box().bindings().inputs();
  const auto saves = inputs.number("saves");
  const auto reminders = inputs.number("reminders");
  const auto theme = inputs.string("theme");
  using gUIkits::Event;
  for (auto event : {Event::mouse_move(x, y), Event::mouse_down(x, y), Event::mouse_up(x, y)}) {
    auto result = app_->dispatch_event(event);
    if (!result) throw std::runtime_error(result.error.message);
  }
  if (inputs.number("saves") != saves) return Action::Save;
  if (inputs.number("reminders") != reminders) return Action::Remind;
  if (inputs.string("theme") != theme) return Action::Theme;
  return Action::None;
}

int Screen::next_wake_ms() const {
  return active_ && (fling_.running() || app_->box().needs_animation_frame()) ? 0 : -1;
}

bool Screen::draw(double timestamp, bool reduced_motion) {
  if (!active_) return false;
  gUIkits::motion::set_reduced_motion(box(), reduced_motion);
  if (reduced_motion) fling_.stop();
  const float delta_ms = clock_.tick(timestamp);
  if (auto ready = preview_.take()) {
    auto *element = box().get_by_id("preview");
    auto *widget = element->widget_as<gUIkits::MarkdownWidget>();
    if (!ready->value || !widget->apply_prepared(*element, *ready->value))
      status("Preview unavailable");
    box().invalidate();
  }
  gUIkits::motion::advance_scroll(fling_, *box().get_by_id("scroll"), delta_ms);
  box().update_time(delta_ms);
  const bool dirty = box().is_dirty();
  if (dirty) box().update();
  if (next_wake_ms() < 0) clock_.reset();
  return dirty;
}

} // namespace pocket_notes
