#pragma once

#include <gUIkits/application/application.h>
#include <openui/agent_preview.h>
#include <optional>

namespace agent_demo {

gUIkits::DesktopApplicationBuilder builder();

class Demo {
public:
  using Clock = openui::AgentStreamSession::QueryClock;
  explicit Demo(gUIkits::Box& box, bool openui = false,
                openui::OpenUILibrary library = openui::OpenUILibrary::Native);
  ~Demo();
  void tick_at(Clock::time_point now);
  std::optional<Clock::time_point> next_wake() const;
  // Advance a synthetic clock in the interaction tests.
  void tick(double seconds);
  void after_layout() { results_.after_layout(); }

  gUIkits::Element* field(std::string_view id) const { return form_.find(id); }
  gUIkits::Element* result_field(std::string_view id) const {
    return results_.find(stream_->generation(), id);
  }
  const openui::AgentSnapshot& report() const { return *stream_->snapshot(); }

private:
  gUIkits::Box& box_;
  const bool openui_;
  const openui::OpenUILibrary library_;
  openui::AgentPreview form_;
  openui::AgentTranscriptWindow results_;
  std::unique_ptr<openui::AgentStreamSession> stream_;
  std::vector<std::string> chunks_;
  std::size_t cursor_ = 0;
  Clock::time_point now_ = Clock::now(), deadline_{};
  std::uint64_t displayed_ = 0;
  std::weak_ptr<const openui::AgentSnapshot> granted_;
  std::optional<std::string> peak_event_;
  enum class Decision { None, Confirm, Reject } decision_ = Decision::None;
  enum class History { None, Save, Restore, Edit } history_ = History::None;
  std::string saved_;
  std::optional<openui::OpenUIPatch> patch_;
  int live_step_ = 0;

  void update_history();
  void refresh_samples();
  void update_report_buttons();
  void authorize_filter();
  void authorize_report();
  void review_peak();
  void show_review(std::uint64_t sequence, const std::string& action, const std::string& summary);
  void review();
  void receive(const std::string& json);
  void start(bool worker, bool slow);
};

} // namespace agent_demo
