#pragma once

#include <gUIkits/motion/fling.h>
#include <gUIkits/motion/frame_clock.h>
#include <gUIkits/application/application.h>
#include <gUIkits/runtime/latest_task.h>
#include <gUIkits/components/markdown_widget.h>

namespace pocket_notes {

// The editor is native. Only the original UTF-8 source crosses this boundary.
class Screen {
public:
  enum class Action { None = 0, Save = 1, Remind = 2, Theme = 3 };

  Screen(gUIkits::graphics::Renderer *renderer, const std::string &xml,
         const std::string &css, const std::string &script, std::string source,
         std::function<void()> wake);
  ~Screen();

  gUIkits::Box &box() { return app_->box(); }
  void edit(std::string source);
  void set_active(bool active);
  void status(std::string message);
  void scroll(float distance);
  Action tap(float x, float y);
  void fling(float velocity);
  bool draw(double timestamp = 0, bool reduced_motion = false);
  int next_wake_ms() const;

private:
  void queue_preview(std::string source, const char *message);
  std::unique_ptr<gUIkits::DesktopApplication> app_;
  gUIkits::runtime::LatestTask<gUIkits::MarkdownWidget::Document> preview_;
  gUIkits::motion::FrameClock clock_;
  gUIkits::motion::Fling fling_;
  bool active_ = true;
};

} // namespace pocket_notes
