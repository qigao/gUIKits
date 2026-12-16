#pragma once

#include "catalog.h"

#include <gUIkits/binding_runtime.h>
#include <gUIkits/gcanvas_window_host.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace chart_gallery {

std::unique_ptr<gUIkits::GCanvasWindowHost> open(const std::filesystem::path &assets,
                                               int width, bool visible);
void check(const gUIkits::GCanvasWindowHostResult &result);

class Gallery {
public:
  Gallery(gUIkits::Box &box, std::filesystem::path assets);
  void select_category(std::string_view category_id);
  void select_toad_playground();
  void select(std::size_t index, bool focus_single = false);
  void set_single_mode(bool single);
  bool single_mode() const { return single_mode_; }
  bool toad_playground_active() const { return toad_playground_active_; }
  const std::string &active_category() const { return active_category_id_; }

private:
  void show_family(Family family);
  void ensure_card(std::size_t index);
  void set_active_sample(std::size_t index, bool preserve_selection);
  void apply_stage_visibility();
  void show_source(bool visible);
  void sync_header_and_layout();

  gUIkits::Box &box_;
  std::filesystem::path assets_;
  std::vector<gUIkits::Element *> category_buttons_;
  gUIkits::Element *toad_category_button_ = nullptr;
  std::vector<gUIkits::Element *> cards_;
  std::vector<gUIkits::Element *> card_focus_buttons_;
  std::vector<gUIkits::Element *> previews_;
  std::vector<std::size_t> card_theme_index_;
  std::string active_category_id_;
  Family active_family_ = Family::gChart;
  std::size_t active_index_ = 0;
  gUIkits::Element *active_plot_ = nullptr;
  bool single_mode_ = false;
  bool source_visible_ = false;
  bool toad_playground_active_ = false;
};

} // namespace chart_gallery
