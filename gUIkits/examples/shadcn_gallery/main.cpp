#include "gallery.h"

#include <iostream>

int main(int, char **argv) {
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    auto host = shadcn_gallery::open(assets, 1120, true);
    shadcn_gallery::check(host->run());
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Shadcn gallery: " << error.what() << '\n';
    return 1;
  }
}
