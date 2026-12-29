#include <gUIkits/components/registry.h>
#include "application.h"
#include "progress_history.h"

#include <gUIkits/application_toad.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <graphics/tango.h>

#include <stdexcept>
#include <utility>

namespace tango_demo {
namespace {

using State = BuildQueue::State;

constexpr char layout[] = R"xml(
<ui name="Tango build queue" xmlns:attr="urn:guikits:attribute" xmlns:on="urn:guikits:event">
  <main id="screen">
    <header id="header">
      <h1>Build queue simulator</h1>
      <p id="run-state" />
    </header>
    <div id="body">
      <div id="dashboard">
        <section id="settings" class="panel">
          <h2>Run settings</h2>
          <p id="profile-label">Build profile</p>
          <select id="profile" attr:aria-labelledby="profile-label">
            <option value="debug" selected="selected">Debug</option>
            <option value="release">Release</option>
          </select>
          <p id="workers-label" />
          <slider id="workers" min="1" max="4" step="1" value="2" attr:aria-labelledby="workers-label" />
          <checkbox id="verify" checked="true">Run verification</checkbox>
          <div id="actions">
            <button id="action">Start build</button>
            <button id="reset">Reset</button>
          </div>
        </section>
        <section id="results" class="panel">
          <h2>Jobs</h2>
          <div class="job-row">
            <p id="job-0" class="job" />
            <progress id="job-bar-0" class="job-bar" tabindex="-1" attr:aria-label="Prepare progress" />
          </div>
          <div class="job-row">
            <p id="job-1" class="job" />
            <progress id="job-bar-1" class="job-bar" tabindex="-1" attr:aria-label="Compile progress" />
          </div>
          <div class="job-row">
            <p id="job-2" class="job" />
            <progress id="job-bar-2" class="job-bar" tabindex="-1" attr:aria-label="Verify progress" />
          </div>
          <div class="job-row">
            <p id="job-3" class="job" />
            <progress id="job-bar-3" class="job-bar" tabindex="-1" attr:aria-label="Package progress" />
          </div>
          <p id="progress-text" />
          <progress id="progress" tabindex="-1" attr:aria-label="Queue progress" />
          <div id="history-tools">
            <h2 id="history-title">Progress history</h2>
            <select id="history-window" attr:aria-label="Progress history window" on:change="set_history_window">
              <option value="24" selected="selected">24 ticks</option>
              <option value="12">12 ticks</option>
            </select>
            <progress-history id="history" focusable="false" attr:role="img"
                              attr:aria-label="Build progress history from 0 to 100 percent" />
          </div>
          <h2 id="activity-title">Activity</h2>
          <p id="activity-0" class="activity" />
          <p id="activity-1" class="activity" />
          <p id="activity-2" class="activity" />
        </section>
      </div>
    </div>
    <footer id="footer">
      <p id="focus" />
      <p>Tab focus  PgUp/Dn scroll  Q quit</p>
    </footer>
  </main>
</ui>
)xml";

gUIkits::StyleLayerSpec styles_layer() {
  using namespace gUIkits;
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("screen")}).apply("w-full h-full flex flex-col bg-[#101923] text-[#e1edf6]").set({
      {"--chart-accent", "#60c1aa"},
      {"--chart-track", "#354a5d"},
  });
  layer.rule({
      {id("screen")},
      {id("screen"), tag("*")}
  }).apply("text-[16px] leading-[16px]");
  layer.rule({
      {id("screen"), tag("h1")},
      {id("screen"), tag("h2")},
      {id("screen"), tag("p")}
  }).apply("m-[0] whitespace-nowrap");
  layer.rule({
      {id("header")},
      {id("footer")}
  }).apply("shrink-0 bg-[#203348]").set("padding", "0 8px");
  layer.rule({id("header")}).apply("h-[16px] flex justify-between items-center");
  layer.rule({id("header"), tag("h1")}).apply("text-[#8de8cf]").set("font-weight", "bold");
  layer.rule({
      {id("run-state")},
      {id("focus")}
  }).apply("text-[#f9d189]");
  layer.rule({id("run-state").attr("data-state", "Complete")}).apply("text-[#8de8cf]");
  layer.rule({id("body")}).apply("min-h-[0]").set({
      {"flex", "1"},
      {"overflow-y", "scroll"},
  });
  layer.rule({id("dashboard")}).apply("flex flex-row w-full max-w-[960px] box-border items-stretch gap-[16px]").set("padding", "16px 8px");
  layer.rule({cls("panel")}).apply("flex min-w-[0] box-border p-[16px] bg-[#162332]").set({
      {"flex", "1 1 0px"},
      {"flex-direction", "column"},
      {"border", "1px solid #3d586d"},
      {"border-radius", "8px"},
  });
  layer.rule({id("screen"), tag("h2")}).apply("text-[#a4c9eb] mb-[16px]").set("font-weight", "bold");
  layer.rule({
      {id("profile")},
      {id("history-window")}
  }).apply("h-[16px]").set({
      {"background-color", "#24394d"},
      {"border-color", "transparent"},
      {"color", "#eff6ff"},
  });
  layer.rule({
      {id("profile"), child_part("option")},
      {id("history-window"), child_part("option")}
  }).set("height", "16px");
  layer.rule({
      {id("profile"), child_part("popup")},
      {id("history-window"), child_part("popup")}
  }).set({
      {"border-color", "transparent"},
      {"background-color", "#24394d"},
  });
  layer.rule({
      {id("profile"), child_part("arrow")},
      {id("history-window"), child_part("arrow")}
  }).set("color", "#a4c9eb");
  layer.rule({
      {id("profile"), child_part("highlight")},
      {id("history-window"), child_part("highlight")}
  }).set("background-color", "#34546a");
  layer.rule({
      {id("profile"), child_part("selection")},
      {id("history-window"), child_part("selection")}
  }).set("background-color", "#316e73");
  layer.rule({id("profile")}).apply("w-full mb-[16px]");
  layer.rule({id("workers")}).apply("h-[16px]").set("margin", "16px 8px");
  layer.rule({id("workers"), child_part("thumb")}).set("background-color", "#e1edf6");
  layer.rule({id("workers"), child_part("track")}).set("background-color", "#354a5d");
  layer.rule({id("workers"), child_part("fill")}).set("background-color", "#60c1aa");
  layer.rule({id("workers"), child_part("thumb")}).set({
      {"width", "8px"},
      {"height", "8px"},
  });
  layer.rule({
      {id("workers"), child_part("track")},
      {id("workers"), child_part("fill")}
  }).set("height", "8px");
  layer.rule({id("workers"), child_tag("thumb")}).set("border", "0");
  layer.rule({id("verify")}).apply("h-[16px] mb-[16px]").set("gap", "0px");
  layer.rule({id("verify"), child_part("box")}).set({
      {"width", "0px"},
      {"height", "0px"},
  });
  layer.rule({
      {id("verify"), child_tag("box")},
      {id("verify"), child_tag("indicator")}
  }).apply("w-[0px] h-[0px]");
  layer.rule({id("actions")}).apply("flex flex-wrap gap-[16px]");
  layer.rule({id("actions"), tag("button")}).apply("h-[32px] text-[#eff6ff] bg-[#24394d]").set({
      {"padding", "0 8px"},
      {"border", "0"},
      {"border-radius", "0"},
      {"box-shadow", "none"},
      {"border-color", "transparent"},
  });
  layer.rule({id("actions"), tag("button").state("focus")}).set("border-color", "transparent");
  layer.rule({id("actions"), id("action")}).apply("bg-[#25534d] min-w-[112px]");
  layer.rule({
      {id("profile").state("focus-visible")},
      {id("history-window").state("focus-visible")}
  }).set("background-color", "#34546a");
  layer.rule({id("workers").state("focus-visible"), child_part("thumb")}).set("background-color", "#f9d189");
  layer.rule({
      {id("verify").state("focus-visible")},
      {id("verify").state("focus-visible"), child_tag("label")}
  }).apply("text-[#f9d189]").set("font-weight", "bold");
  layer.rule({
      {id("actions"), tag("button").state("focus-visible")},
      {id("actions"), id("action").state("focus-visible")}
  }).apply("bg-[#316e73] text-[#f4fffd]").set({
      {"color", "#f4fffd"},
      {"font-weight", "bold"},
  });
  layer.rule({cls("job-row")}).apply("flex items-center h-[16px] gap-[8px]");
  layer.rule({id("screen"), cls("job")}).apply("h-[16px] text-[#b5c6d7]").set({
      {"flex", "0 0 168px"},
      {"white-space", "pre"},
  });
  layer.rule({
      {id("screen"), cls("job").attr("data-state", "Running")},
      {id("screen"), cls("job").attr("data-state", "Done")}
  }).apply("text-[#8de8cf]");
  layer.rule({id("screen"), cls("job").attr("data-state", "Paused")}).apply("text-[#f9d189]");
  layer.rule({cls("job-bar")}).apply("min-w-[0]").set("flex", "1");
  layer.rule({id("screen"), id("progress-text")}).apply("mt-[16px]");
  layer.rule({
      {id("progress")},
      {cls("job-bar")}
  }).apply("h-[16px]");
  layer.rule({
      {id("progress"), child_part("track")},
      {cls("job-bar"), child_part("track")}
  }).set("background-color", "var(--chart-track)");
  layer.rule({
      {id("progress"), child_part("fill")},
      {cls("job-bar"), child_part("fill")}
  }).set("background-color", "var(--chart-accent)");
  layer.rule({
      {id("progress"), child_part("track")},
      {id("progress"), child_part("fill")},
      {cls("job-bar"), child_part("track")},
      {cls("job-bar"), child_part("fill")}
  }).set("height", "16px");
  layer.rule({id("history-tools")}).apply("flex flex-wrap justify-between items-center gap-x-[8px] mt-[16px]");
  layer.rule({id("screen"), id("history-title")}).apply("m-[0]");
  layer.rule({id("history-window")}).apply("w-[128px]");
  layer.rule({id("history")}).apply("w-full h-[16px] text-[#b5c6d7]");
  layer.rule({id("history-window").attr("data-window", "12"), id("history").with_via(StyleRelation::Previous)}).set("--chart-samples", "12");
  layer.rule({id("screen"), id("activity-title")}).set("margin", "16px 0 0");
  layer.rule({id("screen"), cls("activity")}).apply("h-[16px] text-[#b5c6d7]");
  layer.rule({id("footer")}).apply("h-[32px] text-[#b5c6d7] overflow-hidden");
  layer.rule({id("dashboard")}).max_width(639.0f).apply("flex-col");
  layer.rule({cls("panel")}).max_width(639.0f).apply("w-full").set("flex", "0 0 auto");
  return layer;
}

constexpr char controller[] = R"toad(
    function set_history_window(event) {
      if (event.value != "12" && event.value != "24") { return null; };
      return map {mutations: list(
        map {type: "set_attribute", target: event.target, name: "data-window", value: event.value}
      )};
    };
    export("set_history_window");
)toad";

std::unique_ptr<gUIkits::DesktopApplication> build_dashboard(gUIkits::graphics::Renderer& renderer) {
    auto registry = gUIkits::components::standard_registry();
    const auto registration = registry.register_widget("progress-history", [](const gUIkits::UiNodeDefinition&) {
        return std::make_unique<ProgressHistoryWidget>();
    }, gUIkits::UiContentModel::Empty);
    if (registration) throw std::runtime_error(registration.message);

    gUIkits::ToadControllerOptions options;
    options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
    gUIkits::DesktopApplicationBuilder builder(&renderer);
    auto result = builder.widget_registry(std::move(registry))
                        .xml_entry(layout)
                        .style_layer(styles_layer())
                        .script(controller, gUIkits::make_toad_desktop_module_factory(options), "tango-build-queue")
                        .build();
    if (!result) throw std::runtime_error(result.error.message);
    return std::move(result.application);
}

void dispatch_key(gUIkits::DesktopApplication& application, gUIkits::KeyCode key, int mods = 0) {
    auto down = gUIkits::Event::key_down(key, mods);
    if (auto result = application.dispatch_event(down); !result) throw std::runtime_error(result.error.message);
    // Tango reports a press. gUIkits activates buttons on Space release.
    auto up = gUIkits::Event::key_up(key, mods);
    if (auto result = application.dispatch_event(up); !result) throw std::runtime_error(result.error.message);
}

} // namespace

Application::Application(gUIkits::graphics::Renderer& renderer)
    : application_(build_dashboard(renderer)), box_(application_->box()) {
    profile_ = box_.get_by_id("profile")->widget_as<gUIkits::SelectWidget>();
    history_window_ = box_.get_by_id("history-window")->widget_as<gUIkits::SelectWidget>();
    workers_ = box_.get_by_id("workers")->widget_as<gUIkits::SliderWidget>();
    verify_ = box_.get_by_id("verify")->widget_as<gUIkits::CheckboxWidget>();
    action_ = box_.get_by_id("action");
    progress_ = box_.get_by_id("progress")->widget_as<gUIkits::ProgressBarWidget>();
    history_ = box_.get_by_id("history")->widget_as<ProgressHistoryWidget>();
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        const auto id = std::to_string(i);
        jobs_[i] = box_.get_by_id("job-" + id);
        job_bars_[i] = box_.get_by_id("job-bar-" + id)->widget_as<gUIkits::ProgressBarWidget>();
    }
    for (std::size_t i = 0; i < activity_rows_.size(); ++i) {
        activity_rows_[i] = box_.get_by_id("activity-" + std::to_string(i));
    }

    profile_->set_change_callback([this](int, const std::string&) { plan_changed(); });
    workers_->set_change_callback([this](float) { plan_changed(); });
    verify_->set_change_callback([this](bool) { plan_changed(); });
    box_.get_by_id("action")->on_click([this] { activate(); });
    box_.get_by_id("reset")->on_click([this] { reset(); });
    log("Queue ready");
    plan_changed();
}

BuildOptions Application::options() const {
    return {profile_->selected_value() == "release", static_cast<int>(workers_->value()),
            verify_->is_checked()};
}

void Application::plan_changed() {
    if (queue_.state() == State::Idle) queue_.reset(options());
    box_.get_by_id("workers-label")->set_text("Workers: " + std::to_string(options().workers));
    verify_->set_label(verify_->is_checked() ? "[x] Verification on" : "[ ] Verification off");
    refresh();
}

void Application::activate() {
    ++generation_;
    switch (queue_.state()) {
    case State::Running:
        queue_.pause();
        log("Build paused");
        break;
    case State::Paused:
        queue_.resume();
        log("Build resumed");
        break;
    case State::Idle:
    case State::Complete:
        queue_.start(options());
        history_->clear();
        history_->append(queue_.percent());
        log(profile_->selected_value() == "release" ? "Release build started" : "Debug build started");
        break;
    }
    refresh();
}

void Application::reset() {
    ++generation_;
    queue_.reset(options());
    history_->clear();
    log("Queue reset");
    refresh();
}

void Application::log(std::string entry) {
    if (activity_.size() == activity_rows_.size()) activity_.pop_back();
    activity_.push_front(std::move(entry));
    for (std::size_t i = 0; i < activity_.size(); ++i) {
        activity_rows_[i]->set_text(activity_[i]);
    }
}

void Application::refresh() {
    const char* state = "Ready";
    const char* action = "Start build";
    switch (queue_.state()) {
    case State::Running: state = "Running"; action = "Pause"; break;
    case State::Paused: state = "Paused"; action = "Resume"; break;
    case State::Complete: state = "Complete"; action = "Run again"; break;
    case State::Idle: break;
    }
    auto* status = box_.get_by_id("run-state");
    status->set_text(state);
    status->set_attribute("data-state", state);
    action_->set_text(action);

    const bool locked = queue_.state() == State::Running || queue_.state() == State::Paused;
    profile_->set_disabled(locked);
    workers_->set_disabled(locked);
    verify_->set_disabled(locked);
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        const auto& job = queue_.jobs()[i];
        const char* job_status = queue_.job_status(i);
        std::string text = job.name;
        text.resize(12, ' ');
        text += job_status;
        jobs_[i]->set_text(text);
        jobs_[i]->set_attribute("data-state", job_status);
        job_bars_[i]->set_value(job.work == 0 ? 0.0f : 100.0f * job.done / job.work);
    }
    const int percent = queue_.percent();
    progress_->set_value(static_cast<float>(percent));
    box_.get_by_id("progress-text")->set_text("Progress: " + std::to_string(percent) + "%");
    refresh_focus();
}

void Application::refresh_focus() {
    const auto* focused = box_.focused_element();
    const auto id = focused ? focused->element_id_text() : "";
    const char* help = "Tab to choose a control";
    if (id == "profile") help = "Profile: Up/Down or Enter";
    else if (id == "workers") help = "Workers: Left/Right";
    else if (id == "verify") help = "Verification: Space to toggle";
    else if (id == "action") help = "Build action: Enter or Space";
    else if (id == "reset") help = "Reset: Enter or Space";
    else if (id == "history-window") help = "History: Up/Down or Enter";
    box_.get_by_id("focus")->set_text(help);
}

std::uint64_t Application::active_generation() const {
    return queue_.state() == State::Running ? generation_ : 0;
}

void Application::tick(std::uint64_t generation) {
    if (generation == 0 || generation != active_generation()) return;
    const auto previous = queue_.active_job();
    queue_.tick();
    history_->append(queue_.percent());
    if (queue_.active_job() != previous) {
        log(std::string(queue_.jobs()[previous].name) + " finished");
        if (queue_.state() == State::Complete) log("Build complete");
    }
    refresh();
}

bool Application::input(gUIkits::KeyCode key, int mods) {
    if (key == gUIkits::KeyCode::Q ||
        (key == gUIkits::KeyCode::Escape && !profile_->is_expanded() && !history_window_->is_expanded()))
        return false;
    dispatch_key(*application_, key, mods);
    // Snap the two-row menus open or closed in this input-driven frame.
    box_.update_time(64);
    refresh_focus();
    return true;
}

void Application::pointer(gUIkits::Event event) {
    if (auto result = application_->dispatch_event(event); !result)
        throw std::runtime_error(result.error.message);
    box_.update_time(64);
    refresh_focus();
}

void Application::draw(int columns, int rows) {
    box_.set_viewport(columns * gUIkits::graphics::tango::cell_width,
                      rows * gUIkits::graphics::tango::cell_height);
    box_.update_time(0);
    box_.update();
    if (initial_focus_) {
        dispatch_key(*application_, gUIkits::KeyCode::Tab);
        refresh_focus();
        box_.update();
        initial_focus_ = false;
    }
}

} // namespace tango_demo
