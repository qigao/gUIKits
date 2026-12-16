#include "dashboard.h"

#include <iostream>
#include <string_view>

int main(int argc, char **argv) {
  try {
    const bool smoke = (argc > 1 && std::string_view(argv[1]) == "--smoke");
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    auto host = shadcn_dashboard::open(assets, 1280, 820, !smoke);
    if (smoke) {
      for (int i = 0; i < 4; ++i) {
        shadcn_dashboard::check(host->pump_once(0.016));
      }
      shadcn_dashboard::check(host->request_close());
      shadcn_dashboard::check(host->pump_once(0.0));
      std::cout << "guikits_shadcn_dashboard smoke PASS\n";
      return 0;
    }
    shadcn_dashboard::check(host->run());
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "shadcn_dashboard: " << error.what() << '\n';
    return 1;
  }
}
