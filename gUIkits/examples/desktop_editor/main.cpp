#include "application.hpp"

int main(int argc, char **argv) {
  const std::string_view option = argc == 2 ? argv[1] : "";
  const bool native_vulkan = option == "--native-paint-vulkan";
  const bool native_paint = native_vulkan || option == "--native-paint";
  if (argc != 1 && !native_paint) {
    return fail("arguments", "usage: guikits_desktop_editor [--native-paint|--native-paint-vulkan]");
  }

  auto config = window_config(true, native_paint);
  if (native_vulkan) config.window.backend = gcanvas::Backend::Vulkan;
  return with_editor(argv[0], std::move(config), default_graph(), native_paint, false,
                     [](auto &host, const auto &, const auto &) {
    const auto ran = host.run();
    return ran ? EXIT_SUCCESS : fail("desktop loop", ran.error.message);
  });
}
