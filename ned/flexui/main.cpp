#include "workbench.h"

#include <flexUI/gcanvas_window_host.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
namespace fs = std::filesystem;

fs::path assets_path(const fs::path& executable) {
  const fs::path bin = fs::absolute(executable).parent_path();
  for (const auto& candidate : {bin / "ned_assets", fs::current_path() / "ned_assets"}) {
    if (fs::is_regular_file(candidate / "workbench.xml")) return candidate;
  }
  throw std::runtime_error("Cannot locate the NED workbench assets");
}

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct SmokeDocument {
  fs::path file;
  fs::path second;
  fs::path markdown;
  ~SmokeDocument() {
    if (file.empty()) return;
    std::error_code error;
    fs::remove(file, error);
    if (!second.empty()) fs::remove(second, error);
    if (!markdown.empty()) fs::remove(markdown, error);
    fs::remove(file.parent_path(), error);
  }
};

void smoke_test(flexUI::GCanvasWindowHost& host, ned::Workbench& workbench,
                const SmokeDocument& files) {
  auto& app = host.application();
  if (!workbench.open(files.file))
    throw std::runtime_error(app.box().get_by_id("status")->text());
  require(static_cast<bool>(host.pump_once(0)), "Smoke layout did not render");
  auto* editor = app.box().get_by_id("document");
  require(editor && editor->width() > 160 && editor->height() > 160,
          "Document area has no usable viewport");
  require(app.box().focused_element() == editor, "Opened document did not receive keyboard focus");
  auto check_syntax = [&](const char* error) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (workbench.active_document()->highlight.spansForLine(0).empty() &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      require(static_cast<bool>(host.pump_once(0)), "Syntax highlighting frame failed");
    }
    require(!workbench.active_document()->highlight.spansForLine(0).empty(), error);
  };
  check_syntax("The built-in C query did not produce syntax spans");
  auto key = [&](flexUI::KeyCode code, int mods = 0) {
    auto event = flexUI::Event::key_down(code, mods);
    require(static_cast<bool>(app.dispatch_event(event)) && event.handled, "Key was not handled");
  };
  key(flexUI::KeyCode::End);
  key(flexUI::KeyCode::Down, static_cast<int>(flexUI::KeyMod::Alt));
  auto text = flexUI::Event::text_input(" // edited");
  require(static_cast<bool>(app.dispatch_event(text)) && text.handled, "Text input was not handled");
  const std::string original = "int a;\nint b;\n";
  const std::string edited = "int a; // edited\nint b; // edited\n";
  require(workbench.active_document()->state.join() == edited,
          "FlexUI input did not edit both carets");
#ifdef __APPLE__
  const auto modifier = flexUI::KeyMod::Super;
#else
  const auto modifier = flexUI::KeyMod::Control;
#endif
  key(flexUI::KeyCode::Z, static_cast<int>(modifier));
  require(workbench.active_document()->state.join() == original, "Undo did not restore both edits");
  key(flexUI::KeyCode::Z, static_cast<int>(modifier) | static_cast<int>(flexUI::KeyMod::Shift));
  require(workbench.active_document()->state.join() == edited, "Redo did not restore both edits");
  require(workbench.open(files.second), "Second document could not be opened");
  require(workbench.active_document()->state.join() == "<ui name=\"Second tab\"/>\n",
          "Second tab has wrong contents");
  check_syntax("The built-in XML query did not produce syntax spans");
  workbench.close_active();
  require(workbench.active_document()->state.join() == edited, "First tab lost its changes");
  require(workbench.save_active(), "Saved document remained dirty");
  std::ifstream input(files.file, std::ios::binary);
  const std::string written{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  require(written == edited, "Save did not write the new contents");
  require(workbench.open(files.markdown), "Markdown document could not be opened");
  check_syntax("The built-in Markdown inline query did not produce syntax spans");
  require(static_cast<bool>(host.request_close()) && static_cast<bool>(host.pump_once(0)),
          "Smoke window did not shut down");
  std::cout << "NED FlexUI tabs, highlighting, multiple carets, undo and save passed\n";
}

int run(const fs::path& executable, const fs::path& argument) {
  try {
    const bool smoke = argument == "--smoke";
    const auto assets = assets_path(executable);
    const auto initial = !argument.empty() && !smoke ? fs::absolute(argument) : fs::current_path();
    SmokeDocument check;
    if (smoke) {
      const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
      const auto directory = fs::temp_directory_path() / ("ned-flexui-" + std::to_string(stamp));
      require(fs::create_directory(directory), "Cannot create smoke directory");
      check.file = directory / fs::u8path(u8"テスト.c");
      check.second = directory / "second.xml";
      check.markdown = directory / "notes.md";
      std::ofstream(check.file, std::ios::binary) << "int a;\nint b;\n";
      std::ofstream(check.second, std::ios::binary) << "<ui name=\"Second tab\"/>\n";
      std::ofstream(check.markdown, std::ios::binary) << "**Markdown**\n";
    }
    flexUI::GCanvasWindowHostConfig config;
    config.window.title = "NED";
    config.window.width = 1160;
    config.window.height = 760;
    config.window.visible = !smoke;
    config.window.backend = gcanvas::Backend::OpenGL;
    config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;
    auto result = flexUI::GCanvasWindowHost::create(config, ned::Workbench::builder(assets));
    if (!result) throw std::runtime_error(result.error.message + " " +
                                          result.error.application_error.message + " " +
                                          result.error.application_error.ui_error.message);
    auto& host = *result.host;
    ned::Workbench workbench(host.application().box(), assets,
        smoke ? check.file.parent_path() : fs::is_directory(initial) ? initial : initial.parent_path());
    if (smoke) {
      smoke_test(host, workbench, check);
      return 0;
    }
    if (!fs::is_directory(initial)) workbench.open(initial);
    const auto ran = host.run({[&](auto, double) { workbench.tick(); }, {}});
    if (!ran) throw std::runtime_error(ran.error.message);
    return workbench.save_all() ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << "NED: " << error.what() << '\n';
    return 1;
  }
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  return run(argv[0], argc > 1 ? fs::path(argv[1]) : fs::path{});
}
#else
int main(int argc, char** argv) {
  return run(argv[0], argc > 1 ? fs::path(argv[1]) : fs::path{});
}
#endif
