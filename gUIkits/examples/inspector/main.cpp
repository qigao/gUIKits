#include "application.hpp"

int main(int, char **argv) {
  try {
    inspector::with_application(argv[0], 1240, 760, true, [](auto &host, auto &app, auto &mount) {
      const auto ran = host.run({
          [&](auto, double dt) {
            app.tick(dt);
            mount.flush_if_dirty();
          },
          {},
      });
      if (!ran) {
        throw std::runtime_error(ran.error.message);
      }
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Inspector: " << error.what() << '\n';
    return 1;
  }
}
