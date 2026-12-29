#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// commdlg.h requires the Win32 types above.
#include <commdlg.h>
#endif
#include "gallery.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <gUIkits/gcanvas_window_host.h>
#include <iostream>
#include <string_view>

int main(int argc, char **argv) try {
  patterns::Gallery gallery;
  gallery.assets = std::filesystem::absolute(argv[0]).parent_path().u8string() + "/";
#ifdef _WIN32
  gallery.choose_file = [&] {
    wchar_t path[4096]{};
    OPENFILENAMEW request{};
    request.lStructSize = sizeof(request);
    request.lpstrFile = path;
    request.nMaxFile = 4096;
    request.lpstrFilter = L"Images\0*.jpg;*.jpeg;*.png\0All files\0*.*\0";
    request.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&request))
      return;
    std::error_code error;
    auto bytes = std::filesystem::file_size(path, error);
    gallery.file(std::filesystem::path(path).filename().u8string(),
                 error ? -1 : static_cast<long long>(bytes));
  };
#endif
  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "Pocket UI";
  const bool mobile = argc > 1 && std::string_view(argv[1]) == "--mobile";
  config.window.width = mobile ? 390 : 1448;
  config.window.height = mobile ? 780 : 878;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Adaptive;
  // Service the countdown and delayed business actions without presenting idle frames.
  config.adaptive_idle_interval_seconds = config.max_frame_delta_seconds;
  auto built = gUIkits::GCanvasWindowHost::create(config, gallery.builder());
  if (!built)
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
  auto &box = built.host->application().box();
  box.register_font("cjk", gallery.assets + "studio-ui-sc.otf");
#ifdef _WIN32
  auto fonts = std::filesystem::path(std::getenv("WINDIR")) / "Fonts";
  if (std::filesystem::exists(fonts / "msyhbd.ttc"))
    box.register_font("cjk-bold", (fonts / "msyhbd.ttc").string());
  box.register_font("sans-serif", (fonts / "segoeui.ttf").string());
  box.register_font("sans-serif-bold", (fonts / "segoeuib.ttf").string());
#elif defined(__APPLE__)
  box.register_font("sans-serif", "/System/Library/Fonts/Helvetica.ttc");
#else
  box.register_font("sans-serif", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
  box.register_font("sans-serif-bold", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
#endif
  gallery.sample_cover = [&](const auto &source) { return built.host->image_palette(source); };
  gallery.upload_mesh = [&](const auto &source, const patterns::Gallery::Mesh::Pixels &pixels) {
    using Mesh = patterns::Gallery::Mesh;
    built.host->update_rgba_image(source, Mesh::width, Mesh::height, pixels.data(), pixels.size());
  };
  gallery.mount(box);
  bool animate = false;
  auto run = built.host->run({
      [&](auto now, double seconds) {
        const int delay = gallery.advance(float(seconds * 1000), box.media_environment().prefers_reduced_motion,
                                          !animate);
        animate = delay == 0;
        if (delay > 0) built.host->request_wake_at(now + std::chrono::milliseconds(delay));
      },
      [&] {
        // The host drains Toad completions and consumes the previous Box wake
        // between these hooks. Restore focus and renew only active native motion.
        gallery.sync_overlay_focus();
        if (animate)
          box.request_animation_frame();
      }});
  if (!run)
    throw std::runtime_error(run.error.message);
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
