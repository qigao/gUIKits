#include "gallery.h"

#include <algorithm>
#include <iostream>
#include <string_view>

int main(int argc, char **argv) {
  using namespace chart_gallery;
  const auto &catalog = samples();
  const std::string_view requested = argc > 1 ? argv[1] : "";
  if (requested == "--list") {
    for (const auto &sample : catalog) {
      std::cout << sample.category << '\t' << sample.id << '\t' << sample.name << '\n';
    }
    return 0;
  }
  const Category *requested_cat = requested.empty() ? nullptr : find_category(requested);
  const bool requested_toad = (requested == "toad-script");
  const auto it = requested.empty()
      ? catalog.end()
      : std::find_if(catalog.begin(), catalog.end(),
                     [requested](const Sample &sample) { return sample.id == requested; });
  if (argc > 2 || (!requested.empty() && !requested_toad && !requested_cat && it == catalog.end())) {
    std::cerr << "Usage: guikits_chart_gallery [--list | category-id | toad-script | sample-id]\n";
    return 2;
  }
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    auto host = open(assets, 1280, true);
    Gallery gallery(host->application().box(), assets);
    if (requested.empty()) {
      gallery.select_category("basic");
    } else if (requested_toad) {
      gallery.select_toad_playground();
    } else if (requested_cat) {
      gallery.select_category(requested_cat->id);
    } else {
      gallery.select(static_cast<std::size_t>(it - catalog.begin()), /*focus_single=*/true);
    }
    check(host->run());
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Chart Gallery: " << error.what() << '\n';
    return 1;
  }
}
