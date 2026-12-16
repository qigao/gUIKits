#include "application.hpp"

int main(int argc, char **argv) {
  using namespace relay;
  try {
    const bool compact = argc > 1 && std::string_view(argv[1]) == "--compact";
    with_application(argv[0], profile_file(), compact ? 340 : 414, compact ? 720 : 824, true,
                     [](auto &host, auto &phone) {
      const auto ran = host.run({
          [&](Clock::time_point now, double) { phone.advance(now); },
          [&] { phone.after_frame(); },
      });
      if (!ran) throw std::runtime_error(ran.error.message);
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Relay: " << error.what() << '\n';
    return 1;
  }
}
