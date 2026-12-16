#pragma once

#include "chat.h"
#include <gUIkits/application.h>
#include <filesystem>

namespace telemoji {

// Android and desktop mount the same widget tree and chat model.
class App {
public:
  App(Json data, std::filesystem::path preferences_file);
  ~App();

  gUIkits::DesktopApplicationBuilder builder();
  void attach(gUIkits::Box &box);
  void advance();
  void sync_fields();
  int focused_field() const;
  std::string field_text(Field field) const;
  void edit_field(Field field, std::string text, int cursor);
  bool back();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace telemoji
