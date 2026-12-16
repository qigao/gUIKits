#include "application.hpp"

int main(int argc, char **argv) {
  using namespace telemoji;
  try {
    const std::string mode = argc > 1 ? argv[1] : "";
    const bool compact = mode == "--compact" || mode == "--mobile" || mode == "--mobile-chat";
    with_application(argv[0], desktop_preferences_file(), compact ? 408 : 1040, 700,
                     true, !compact || mode == "--mobile-chat", mode == "--dark",
                     [](auto &host, auto &, auto &display) {
      const auto ran = host.run({
          [&](Clock::time_point now, double) { display.advance(now); },
          [&] { display.sync_fields(); },
      });
      if (!ran) throw std::runtime_error(ran.error.message);
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Telemoji: " << error.what() << '\n';
    return 1;
  }
}
