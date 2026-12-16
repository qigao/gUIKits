#include "application.hpp"

int main(int argc, char **argv) {
  using namespace toadstudio;
  try {
    bool start_preview = false;
    fs::path project_path;
    for (int i = 1; i < argc; ++i) {
      const std::string_view argument = argv[i];
      if (argument == "--live") start_preview = true;
      else if (argument == "--project" && i + 1 < argc) project_path = fs::u8path(argv[++i]);
      else throw std::runtime_error("Usage: guikits_toadstudio [--project FILE] [--live]");
    }
    const auto asset = fs::absolute(argv[0]).parent_path() / "toadstudio-project.json";
    const auto preferences = font_settings_path();
    if (project_path.empty()) {
      project_path = preferences.empty() ? fs::current_path() / "toadstudio-workspace.json"
                                        : preferences.parent_path() / "project.json";
    }
    with_application(asset, preferences, project_path, start_preview, true,
                     [](auto &host, auto &editor, auto &) {
      const auto ran = host.run({
          [&](Clock::time_point now, double) { editor.frame(now); },
          [&] { editor.after_frame(Clock::now()); },
      });
      if (!ran) throw std::runtime_error(ran.error.message);
      editor.consume_edits();
      if (!editor.save()) throw std::runtime_error("Could not save the project on close");
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "ToadStudio: " << error.what() << '\n';
    return 1;
  }
}
