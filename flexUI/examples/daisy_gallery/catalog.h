#pragma once

#include <flexUI/application.h>

#include <cstddef>
#include <string>
#include <vector>

namespace daisy_gallery {

std::string compose_xml(const std::string &shell, const std::string &components,
                        const std::vector<std::string> &themes);
flexUI::WidgetRegistry widget_registry();

class Catalog {
public:
  void connect(flexUI::Box &box);
  void tick(flexUI::Box &box, double seconds);

private:
  double countdown_ = 0;
  double rotate_elapsed_ = 0;
  std::size_t rotate_index_ = 0;
};

} // namespace daisy_gallery
