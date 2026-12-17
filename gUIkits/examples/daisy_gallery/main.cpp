#include "application.hpp"

int main(int, char **argv) {
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "daisy_gallery_assets";
    const auto inventory = gUIkits::JsonValue::parse(read_asset(assets / "catalog.json"));
    daisy_gallery::Catalog catalog;
    auto host = open_gallery(assets, inventory, 1100, true, catalog);
    const auto ran = host->run({
        [&](auto, double seconds) { catalog.tick(host->application().box(), seconds); },
        {},
    });
    if (!ran)
      throw std::runtime_error(ran.error.message + " " + ran.error.application_error.message);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Component Gallery: " << error.what() << '\n';
    return 1;
  }
}
