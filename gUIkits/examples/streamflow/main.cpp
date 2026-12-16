#include "application.hpp"

int main(int, char **argv) {
  try {
    streamflow::with_application(argv[0], 1360, 820, true, [](auto &host, auto &app, auto &) {
      const auto ran = host.run({
          [&](auto, double dt) { app.tick(dt); },
          {},
      });
      if (!ran) {
        throw std::runtime_error(ran.error.message);
      }
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "StreamFlow: " << error.what() << '\n';
    return 1;
  }
}
