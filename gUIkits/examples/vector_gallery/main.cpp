#include "application.hpp"

int main(int argc, char **argv) {
  try {
    const std::string_view mode = argc > 1 ? argv[1] : "shapes";
    if (mode != "shapes" && mode != "paths" && mode != "rough") {
      std::cerr << "Usage: guikits_vector_gallery [shapes|paths|rough]\n";
      return 2;
    }
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "vector_gallery_assets";
    auto host = open_gallery(assets, 1060, true);
    Gallery gallery(host->application().box());
    gallery.show(mode);
    check_host(host->run({{}, [&] { gallery.after_frame(); }}));
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Vector Gallery: " << error.what() << '\n';
    return 1;
  }
}
