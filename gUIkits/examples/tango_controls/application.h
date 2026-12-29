#pragma once

#include "build_queue.h"

#include <gUIkits/application/application.h>

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>

namespace gUIkits {
class CheckboxWidget;
class ProgressBarWidget;
class SelectWidget;
class SliderWidget;
}

namespace tango_demo {

class ProgressHistoryWidget;

class Application {
public:
    explicit Application(gUIkits::graphics::Renderer& renderer);

    bool input(gUIkits::KeyCode key, int mods);
    void pointer(gUIkits::Event event);
    void draw(int columns, int rows);
    void tick(std::uint64_t generation);
    std::uint64_t active_generation() const;

private:
    BuildOptions options() const;
    void plan_changed();
    void activate();
    void reset();
    void log(std::string entry);
    void refresh();
    void refresh_focus();

    std::unique_ptr<gUIkits::DesktopApplication> application_;
    gUIkits::Box& box_;
    BuildQueue queue_;
    std::uint64_t generation_ = 0;
    bool initial_focus_ = true;
    gUIkits::SelectWidget* profile_;
    gUIkits::SelectWidget* history_window_;
    gUIkits::SliderWidget* workers_;
    gUIkits::CheckboxWidget* verify_;
    gUIkits::Element* action_;
    gUIkits::ProgressBarWidget* progress_;
    ProgressHistoryWidget* history_;
    std::array<gUIkits::Element*, BuildQueue::job_count> jobs_{};
    std::array<gUIkits::ProgressBarWidget*, BuildQueue::job_count> job_bars_{};
    std::array<gUIkits::Element*, 3> activity_rows_{};
    std::deque<std::string> activity_;
};

} // namespace tango_demo
