#pragma once
#include "native/itinerary.h"
#include "details.h"
#include "layout.h"
#include <bitset>
#include <functional>
#include <gUIkits/application/application.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/mesh_gradient.h>
#include <gUIkits/interaction/swipe_progress.h>
#include <gUIkits/motion/stack.h>
#include <optional>
#include <string>
#include <vector>

namespace patterns {
struct Destination {
  const char *name, *duration, *alias;
  int price, slide;
};
inline constexpr Destination places[] = {{"雪山", "6 天 5 晚", "xueshan snow mountains", 3960, 0},
                                         {"沙漠", "4 天 3 晚", "shamo desert", 3460, 1},
                                         {"沙漠观星", "1 晚", "shamo stargazing", 680, 1},
                                         {"海岛", "5 天 4 晚", "haidao island", 2980, 2}};
inline constexpr int slide_place[] = {0, 1, 3};
inline constexpr char seat_rows[] = "FEDCBA";
bool available(int row, int column);
std::string money(int amount);

// Resolved once per style change, shared by the board and detail canvases.
struct BoardPalette {
  unsigned canvas, surface, raised, well, line, ink, secondary, muted;
  unsigned accent, primary, tint, selected, positive, positiveTint, danger;
  bool dark;
};

class Gallery {
public:
  gUIkits::DesktopApplicationBuilder builder(gUIkits::graphics::Renderer *renderer = nullptr);
  void mount(gUIkits::Box &box, bool play_splash = true);
  // Only navigation and public display state cross process recreation.
  struct SavedView {
    float scroll, clock_ms;
    int slide;
    Tile page;
    int image, pass;
    gUIkits::interaction::PanZoom camera;
    int seat, flight_row, sort_column;
    bool confirmed, descending;
    int appearance;
  };
  SavedView save_view() const;
  void restore_view(const SavedView &state);
  void resume_after(double elapsed_ms);
  void release_graphics();
  bool dismiss_splash();
  void use_styled_backdrops(bool enabled);
  int advance(float milliseconds, bool reduced_motion, bool waking = false);
  // Timestamp gesture samples between display frames without advancing Motion.
  void sample_input(float since_frame_ms) { input_ms_ = clock_ + since_frame_ms; }
  bool can_go_back() const { return back_target() != BackTarget::System; }
  bool back();
  bool begin_back_preview(bool from_right);
  void update_back_preview(float progress);
  void finish_back_preview(bool commit);
  void file(std::string name, long long bytes);
  bool preparing() const { return dialog_ == TripDialog::Extras; }
  std::function<void()> choose_file;
  std::string assets;
  using Mesh = gUIkits::MeshGradient;
  std::function<Mesh::Palette(const std::string &)> sample_cover;
  std::function<void(const std::string &, const Mesh::Pixels &)> upload_mesh;
  void sync_overlay_focus();
  int editor() const;
  std::string value() const;
  void edit_search(std::string text);
  void submit();
  gUIkits::Element *scroll_viewport() const;
  bool gestures_at(float x, float y) const;
  bool horizontal_drag() const {
    return guide_swipe_.tracking() || drag_ == Explore || drag_ == Options ||
           (drag_ == Itinerary && itinerary_.horizontal_drag());
  }
  bool dark_surface() const { return dark_ || detail_.photo() || detail_.origin == Bag; }
  void cancel_drag();
  bool pinch(float x, float y, float factor, float dx, float dy);
  bool showing_detail() const {
    return trip_open() || detail_.active() || dialog_ == TripDialog::Appearance;
  }
  std::function<void()> selection_feedback;

private:
  friend struct BoardTest;
  gUIkits::WidgetRegistry widgets();
  void paint_splash(const gUIkits::Element &element, gUIkits::RenderCommandList &out) const;
  Detail detail_;
  bool styled_backdrops_ = false, menu_visible_ = false;
  bool trip_open() const;
  enum class BackTarget { System, Launch, Appearance, Trip, Detail, Reveal, Editor, Panel, Seat, Notices };
  BackTarget back_target() const;
  gUIkits::interaction::SwipeProgress guide_swipe_;
  std::optional<float> preview_start_;
  bool guide_can_swipe() const;
  float guide_start_x_ = 0, guide_start_y_ = 0;
  std::optional<float> guide_drag_x_;
  bool guide_swipe_at(float x, float y) const;
  void guide_pointer(const gUIkits::Event &event);
  void release_guide(bool cancel);
  bool trip_visible_ = false, dark_ = false;
  void sync_appearance();
  const BoardPalette &palette() const;
  mutable BoardPalette palette_{};
  mutable std::optional<uint64_t> palette_signature_;
  std::array<float, 4> section_offsets_{};
  bool has_board_navigation() const { return width_ < 650 && height_ >= 440 && focus_ < 0; }
  void sync_board_navigation();
  enum class TripDialog { None, Verify, Places, Dates, Extras, Appearance };
  TripDialog dialog_ = TripDialog::None;
  bool board_covered_ = false;
  int photo_zoom_label_ = 100;
  std::optional<Detail> lodging_parent_;
  void preview_room(int index);
  Frame room_frame(const Detail &parent, int index) const;
  void open_detail(Tile tile, int index = 0);
  void close_detail();
  void detail_controls();
  void dirty_detail();
  void detail_action(const std::string &id);
  void detail_tap(float x, float y);
  bool detail_input(const gUIkits::Event &e);
  bool advance_detail(float ms, bool reduced);
  Frame source_frame() const;
  void paint_detail(const std::string &id, gUIkits::RenderCommandList &out) const;
  void paint_extra(gUIkits::RenderCommandList &out, const Detail &v) const;
  bool extra_input(const gUIkits::Event &e);
  void track(int delta);
  void prepare_cover(int index);
  void prepare_idle_photo();
  bool update_mesh(float ms, bool reduced);
  static constexpr auto mesh_source = "pocket-ui/player-mesh";
  Mesh mesh_;
  Mesh::Palette previous_palette_{};
  std::array<std::optional<Mesh::Palette>, 3> palettes_;
  Mesh::Pixels mesh_pixels_;
  int mesh_track_ = -1;
  float mesh_age_ = 0, mesh_phase_ = 0, mesh_elapsed_ = 0;
  bool reduced_motion_ = false;
  int track_ = 0, fare_days_ = 14, fare_day_ = 29, hotel_ = 0;
  float played_ = 42, volume_ = .65f;
  bool playing_ = false;
  int reserved_hotel_ = -1;
  bool stays_loaded_ = false;
  void paint_stays(gUIkits::RenderCommandList &out, const Detail &v) const;
  bool stays_input(const gUIkits::Event &event);
  void favorite_hotel(int index);
  void reload_stays();
  void toggle_hotel_map();
  void select_hotel(int index);
  void hotel_map_tap(float x, float y);
  void paint_hotel_map(gUIkits::RenderCommandList &out, const Detail &v) const;
  void paint_hotel_sheet(gUIkits::RenderCommandList &out, const Detail &v) const;
  void reserve_hotel();
  std::array<bool, 3> favorites_{};
  gUIkits::Element &get(Tile tile) const;
  void layout();
  void focus_panel(int tile);
  bool in_view(Tile tile) const;
  void refresh(Tile tile);
  std::bitset<Count> deferred_paint_;
  bool advance_board(float ms, float visual_ms, bool reduced);
  bool advance_deadlines(float ms, bool reduced);
  bool input(Tile tile, const gUIkits::Event &e);
  void paint(Tile tile, gUIkits::RenderCommandList &out) const;
  void mount_board();
  void reset_flight();
  const std::string &flight_number() const;
  static constexpr float upload_duration = 1450;
  void set_upload_progress(int percent);
  void update_lock_button();
  void sync_booking();
  void lock_price();
  void slide(int delta);
  void tap(Tile tile, float x, float y);
  int seat_at(float x, float y) const;
  int nights() const;
  std::string stay_dates() const;
  void notify();
  gUIkits::Box *box_ = nullptr;
  float width_ = 0, height_ = 0;
  int focus_ = -1;
  float previous_scroll_ = 0;
  std::array<float, Count> scale_{};
  ItineraryCard itinerary_;
  int faq_ = 1;
  bool direct_ = true, bell_ = false, network_ = false, alerts_ = true,
       liked_ = false, claimed_ = false;
  int trip_ = 1, budget_ = 7000, rating_ = 4, preferences_ = 10;
  bool exchange_ = false;
  std::string query_, feedback_;
  float upload_end_ = 0, feedback_ms_ = 0;
  std::vector<int> matches_;
  int match_ = 0, slide_ = 0;
  bool searching_ = false;
  gUIkits::motion::Spring offset_;
  float initial_offset_ = 0;
  bool map_detail_ = false;
  gUIkits::motion::Spring map_zoom_{1, 0};
  float map_x_ = 0, map_y_ = 0;
  float map_press_x_ = 0, map_start_x_ = 0, map_start_y_ = 0;
  std::string people_ = "2";
  bool choosing_ = false, locked_ = false;
  float locking_ = 0;
  int seat_ = 44, hover_ = -1;
  bool confirmed_ = false;
  int drag_ = -1;
  float origin_ = 0, displacement_ = 0;
  gUIkits::motion::Spring island_, expand_;
  gUIkits::motion::NotificationSequence notices_{570, 250, 9200};
  bool boarding_ = false, expanded_ = false, gate_changed_ = false;
  float clock_ = 0, input_ms_ = 0;
};
} // namespace patterns
