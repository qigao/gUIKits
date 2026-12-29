#pragma once

#include <gUIkits/application/application.h>
#include <openui/agent_preview.h>
#include <filesystem>

namespace agent_demo {

gUIkits::DesktopApplicationBuilder gallery_builder();
bool load_fonts(gUIkits::Box& box, const std::filesystem::path& assets);

// Local preview only. A bundled task list demonstrates in-memory replies.
class Gallery {
public:
  using Clock = openui::AgentStreamSession::QueryClock;
  enum class Mode { Programs, Markdown };
  Gallery(gUIkits::Box& box, const std::filesystem::path& path, bool bundled = false, Mode mode = Mode::Programs);
  ~Gallery();
  void select(size_t index);
  size_t count() const { return pages_.size(); }
  void tick(Clock::time_point now, bool fast = false);
  void after_layout();
  std::optional<Clock::time_point> next_wake() const { return paused_ ? std::nullopt : next_; }
  const auto& page() const { return *session_->snapshot(); }
  gUIkits::Element* find(std::string_view id) const { return view_.find(session_->generation(), id); }

private:
  gUIkits::Box& box_;
  openui::AgentTranscriptWindow view_;
  struct Program {
    std::string source;
    openui::OpenUILibrary library;
  };
  static std::vector<Program> programs(const std::filesystem::path& path, Mode mode);
  const Mode mode_;
  std::vector<Program> pages_;
  std::unique_ptr<openui::AgentStreamSession> session_;
  struct TaskList;
  std::unique_ptr<TaskList> tasks_;
  size_t current_ = 0;
  bool restart_ = true, scroll_top_ = false, jump_latest_ = false, bundled_ = false, paused_ = false;
  std::optional<Clock::time_point> next_;
  void status(const std::string& text, bool error = false);
  void playback();
  void display(bool first);
};

} // namespace agent_demo
