#include "demo.h"
#include "gallery.h"
#include <gUIkits/components/label_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>
#include <gUIkits/gcanvas_window_host.h>

#include <iostream>
#include <stdexcept>

namespace {
int run_gallery(gUIkits::GCanvasWindowHost& host, const std::filesystem::path& path, bool bundled, bool smoke,
                agent_demo::Gallery::Mode mode) {
  using Clock = agent_demo::Gallery::Clock;
  agent_demo::Gallery sample(host.application().box(), path, bundled, mode);
  const auto timeout = Clock::now() + std::chrono::seconds(60);
  size_t index = 0;
  gUIkits::GCanvasWindowHostFrameHooks hooks;
  hooks.before_frame = [&](auto now, double) {
    if (smoke && now >= timeout) throw std::runtime_error("Gallery timed out");
    sample.tick(now, smoke);
    // Resolve the new geometry before the host paints. Correcting the
    // scroll offset after presentation would show one frame at the old Y.
    host.application().box().update_view(false);
    sample.after_layout();
    if (auto wake = sample.next_wake()) host.request_wake_at(*wake < now ? now : *wake);
    if (smoke) host.request_wake_at(timeout);
  };
  hooks.after_frame = [&] {
    if (!smoke || index == sample.count() || !sample.page().closed()) return;
    const auto& page = sample.page();
    if (!page.diagnostics.empty()) throw std::runtime_error(page.diagnostics.front());
    if (mode == agent_demo::Gallery::Mode::Markdown) {
      if (!page.document || page.openui() || (bundled && !page.find("sites")))
        throw std::runtime_error("Missing Markdown output");
      for (const auto& block : page.blocks)
        if (block.state == openui::AgentBlockState::Error) throw std::runtime_error(block.error);
    } else if (page.blocks.empty() || !page.blocks.front().creates) {
      throw std::runtime_error("Missing gallery output");
    }
    for (const auto& entry : page.controls) {
      if (!entry->is_plot() || entry->id.empty()) continue;
      auto* element = sample.find(entry->id);
      auto* state = element ? element->attribute("data-chart-state") : nullptr;
      if (!state || *state != "completed") throw std::runtime_error("Chart failed to mount " + entry->id);
    }
    if (++index < sample.count()) {
      sample.select(index);
      host.request_wake_at(Clock::now());
    } else if (auto close = host.request_close(); !close) throw std::runtime_error(close.error.message);
  };
  if (auto run = host.run(std::move(hooks)); !run) throw std::runtime_error(run.error.message);
  if (smoke && index != sample.count()) throw std::runtime_error("Gallery closed early");
  return 0;
}
} // namespace

int main(int argc, char** argv) try {
  bool smoke = false, openui = false, react_ui = false, gallery = false;
  auto mode = agent_demo::Gallery::Mode::Programs;
  std::filesystem::path path;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--smoke") smoke = true;
    else if (std::string_view(argv[i]) == "--openui") openui = true;
    else if (std::string_view(argv[i]) == "--react-ui") openui = react_ui = true;
    else if (std::string_view(argv[i]) == "--gallery" || std::string_view(argv[i]) == "--markdown") {
      if (gallery) throw std::invalid_argument("Choose one input mode");
      gallery = true;
      if (std::string_view(argv[i]) == "--markdown") mode = agent_demo::Gallery::Mode::Markdown;
      if (i + 1 < argc && std::string_view(argv[i+1]).rfind("--",0) != 0) path = argv[++i];
    } else throw std::invalid_argument("Expected --openui, --react-ui, --gallery [file], --markdown [file] or --smoke");
  }
  if (openui && gallery) throw std::invalid_argument("Choose one input mode");
  const bool document = mode == agent_demo::Gallery::Mode::Markdown;
  gUIkits::GCanvasWindowHostConfig config;
  config.window.visible = !smoke;
  config.window.title = document ? "Streaming Markdown" : gallery ? "OpenUI gallery" :
                        openui ? "OpenUI | Service latency" : "Agent playground | Service latency";
  config.window.width = 1080;
  config.window.height = 780;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Adaptive;
  auto result = gUIkits::GCanvasWindowHost::create(config, gallery ? agent_demo::gallery_builder() : agent_demo::builder());
  if (!result) throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  const auto assets = std::filesystem::absolute(argv[0]).parent_path();
  const bool emoji = agent_demo::load_fonts(result.host->application().box(), assets);
  if (smoke && !emoji) throw std::runtime_error("Missing or invalid bundled emoji font or sequence table");
  if (gallery) {
    const auto file = document ? "streaming.md" : "openui_gallery.md";
    return run_gallery(*result.host, path.empty() ? assets / file : path, path.empty(), smoke, mode);
  }
  agent_demo::Demo demo(result.host->application().box(), openui,
                        react_ui ? openui::OpenUILibrary::ReactUI : openui::OpenUILibrary::Native);
  using Clock = agent_demo::Demo::Clock;
  const auto timeout = Clock::now() + std::chrono::seconds(20);
  gUIkits::Element* chart = nullptr;
  enum class Step { Start, Refresh, Review, Result } step = Step::Start;
  bool complete = false;
  gUIkits::GCanvasWindowHostFrameHooks hooks;
  hooks.before_frame = [&](auto now, double) {
    // Animation deltas are capped by the host. Report deadlines use elapsed
    // wall time even when the event loop has been idle for several seconds.
    if (smoke && now >= timeout) throw std::runtime_error("Report timed out");
    demo.tick_at(now);
    result.host->application().box().update_view(false);
    demo.after_layout();
    if (auto wake = demo.next_wake()) result.host->request_wake_at(*wake < now ? now : *wake);
    if (smoke) result.host->request_wake_at(timeout);
  };
  hooks.after_frame = [&] {
    if (!smoke || complete || !demo.report().closed()) return;
    const auto* rows = demo.report().find("rows");
    if (!rows || rows->rows.size() != 6 || !demo.report().diagnostics.empty() ||
        demo.report().openui() != openui)
      throw std::runtime_error("Incomplete report");
    auto& box = result.host->application().box();
    auto press = [&](gUIkits::Element* target, gUIkits::KeyCode code, Step next) {
      if (!target) throw std::runtime_error("Missing report control");
      step = next;
      box.set_focus(target);
      auto key = gUIkits::Event::key_down(code);
      box.dispatch_event(key);
      result.host->request_wake_at(Clock::now());
    };
    if (openui) {
      if (step == Step::Start) {
        chart = demo.result_field("plot");
        if (!chart) throw std::runtime_error("Missing live dashboard");
        return press(demo.result_field("live"), react_ui ? gUIkits::KeyCode::Down : gUIkits::KeyCode::Space,
                     Step::Refresh);
      }
      if (chart != demo.result_field("plot")) throw std::runtime_error("Live chart replaced");
      if (step == Step::Refresh) {
        if (rows->rows.front().at(0) != "10:02") return;
        return press(demo.result_field("peak"), gUIkits::KeyCode::Enter, Step::Review);
      }
      if (step == Step::Review) {
        if (!demo.report().pending_effect || demo.next_wake() ||
            box.focused_element() != box.get_by_id("reject")) throw std::runtime_error("Missing review");
        return press(box.get_by_id("confirm"), gUIkits::KeyCode::Enter, Step::Result);
      }
      if (demo.report().pending_effect || box.focused_element() != demo.result_field("peak") ||
          box.get_by_id("summary")->widget_as<gUIkits::LabelWidget>()->text() != "API peak   156 ms at 10:04")
        throw std::runtime_error("Incorrect action result");
    }
    complete = true;
    if (auto close = result.host->request_close(); !close) throw std::runtime_error(close.error.message);
  };
  if (auto run = result.host->run(std::move(hooks)); !run) throw std::runtime_error(run.error.message);
  if (smoke && !complete) throw std::runtime_error("Window closed before the report finished");
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
