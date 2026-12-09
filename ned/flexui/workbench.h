#pragma once

#include "editor_widget.h"

#include <flexUI/application.h>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace flexUI {
class InputWidget;
class TabsWidget;
}

namespace ned {

// Mounts the NED workbench on the owning thread of a FlexUI application.
// The Box and its document widget must outlive this object.
class Workbench {
public:
  static flexUI::DesktopApplicationBuilder builder(const std::filesystem::path& assets);
  Workbench(flexUI::Box& box, const std::filesystem::path& assets,
            std::filesystem::path initial_directory);
  ~Workbench();

  bool open(const std::filesystem::path& path);
  bool save_active();
  bool save_all();
  void close_active();
  void tick();
  const Document* active_document() const;

private:
  class FileList;
  void refresh_files();
  void activate(int index);
  void refresh_tabs();
  void update_status();
  void status(const std::string& message);
  void find_next(const std::string& query);
  bool shortcut(const flexUI::Event& event);

  flexUI::Box& box_;
  std::filesystem::path directory_;
  std::string notice_;
  std::vector<std::shared_ptr<Document>> documents_;
  int active_ = -1;
  flexUI::Element& editor_element_;
  EditorWidget& editor_;
  flexUI::Element& path_element_;
  flexUI::InputWidget& path_;
  flexUI::Element& filter_element_;
  flexUI::InputWidget& filter_;
  flexUI::Element& search_element_;
  flexUI::InputWidget& search_;
  flexUI::Element& files_element_;
  FileList& files_;
  flexUI::Element& tabs_element_;
  flexUI::TabsWidget& tabs_;
  flexUI::Element& status_;
};

} // namespace ned
