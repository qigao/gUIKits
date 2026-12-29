#include <gUIkits/core/presentation.h>
#include <gUIkits/interaction/swipe_reveal.h>
#include "gallery.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <gUIkits/application_toad.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/presets/mobile_ui.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/components/mobile_widgets.h>
#include <gUIkits/components/picker_widgets.h>
#include <stdexcept>

namespace patterns {
using namespace gUIkits;
using std::to_string;
extern const char app_xml[], app_css[], app_script[];

bool available(int r, int c) {
  constexpr const char *map[] = {"10110101", "10011010", "01101011",
                                 "10110011", "01101110", "01011001"};
  return r >= 0 && r < 6 && c >= 0 && c < 8 && map[r][c] == '1';
}
std::string money(int amount) {
  auto s = to_string(amount);
  if (s.size() > 3)
    s.insert(s.size() - 3, ",");
  return "¥" + s;
}

namespace {
std::string lower(std::string s) {
  for (auto &ch : s)
    ch = char(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}
std::string px(float value) { return to_string(value) + "px"; }
void bounds(Element &el, float x, float y, float w, float h) {
  el.set_custom_property("--x", px(x));
  el.set_custom_property("--y", px(y));
  el.set_custom_property("--w", px(w));
  el.set_custom_property("--h", px(h));
}
} // namespace

DesktopApplicationBuilder Gallery::builder(graphics::Renderer *renderer) {
  DesktopApplicationBuilder builder(renderer);
  std::string path;
  for (char ch : assets) {
    switch (ch) {
    case '&':
      path += "&amp;";
      break;
    case '"':
      path += "&quot;";
      break;
    case '<':
      path += "&lt;";
      break;
    case '>':
      path += "&gt;";
      break;
    default:
      path += ch;
    }
  }
  std::string document = app_xml;
  for (size_t i = 0; (i = document.find("{assets}", i)) != std::string::npos; i += path.size())
    document.replace(i, 8, path);

  ToadControllerOptions options;
  options.execution_mode = ToadExecutionMode::Interpreter;
  builder.widget_registry(widgets())
      .xml_entry(std::move(document))
      .style_layer(mobile_ui_style_layer())
      .css_entry(app_css)
      .script(app_script, make_toad_desktop_module_factory(options), "pocket-trip")
      .binding_input_string("board_count", "2")
      .binding_input_string("party_run", "")
      .binding_input_string("board_duration", "7 晚")
      .binding_input_string("board_total", "4,964")
      .binding_input_bool("board_long_price", false)
      .binding_input_bool("otp_ok", false)
      .binding_input_bool("otp_error", false)
      .binding_input_string("otp_status", "短信验证码已发送")
      .binding_input_bool("launch_hidden", true)
      .binding_input_string("launch_run", "")
      .binding_input_bool("trip_hidden", true)
      .binding_input_bool("expanded", false)
      .binding_input_string("sheet_stop", "1")
      .binding_input_bool("viewing_photos", false)
      .binding_input_bool("reading", false)
      .binding_input_string("guide_run", "")
      .binding_input_bool("reserved", false)
      .binding_input_bool("verifying", false)
      .binding_input_bool("finding", false)
      .binding_input_bool("dating", false)
      .binding_input_bool("preparing", false)
      .binding_input_bool("choosing_appearance", false)
      .binding_input_string("appearance_run", "")
      .binding_input_string("appearance", "system")
      .binding_input_string("flight", "")
      .binding_input_string("flight_summary", "")
      .binding_input_string("extras_label", "")
      .binding_input_string("page", "0")
      .binding_input_string("trip_query", "")
      .binding_input_string("price_open", "false")
      .binding_input_string("breakdown", "")
      .binding_input_string("feedback", "")
      .binding_input_string("order_feedback", "")
      .binding_input_string("order_revision", "0")
      .binding_input_bool("invalid_code", false)
      .binding_input_string("guests", "")
      .binding_input_string("total", "");
  for (auto name : {"place", "duration", "plan", "code", "code_hint", "unit", "status", "action",
                    "guide_first", "guide_second", "guide_third", "guide_line1", "guide_line2",
                    "guide_line3", "guide_line4", "guide_line5", "guide_line6", "guide_kit",
                    "guide_tip", "guide_timing"})
    builder.binding_input_string(name, "");
  return builder;
}

Element &Gallery::get(Tile tile) const { return *box_->get_by_id(panels[tile].id); }
bool Gallery::in_view(Tile tile) const {
  if (board_covered_ || (focus_ >= 0 && tile != focus_))
    return false;
  const auto &panel = get(tile);
  const auto &scroll = *box_->get_by_id("scroll");
  const float y = panel.absolute_y() - scroll.absolute_y();
  return y < scroll.height() && y + panel.height() > 0;
}

void Gallery::refresh(Tile tile) {
  if (!in_view(tile)) {
    deferred_paint_.set(tile);
    return;
  }
  deferred_paint_.reset(tile);
  get(tile).mark_paint_dirty();
}

void Gallery::mount(Box &box, bool play_splash) {
  box_ = &box;
  if (play_splash) {
    box.bindings().inputs().set_string("launch_run", "enter");
    box.bindings().inputs().set_bool("launch_hidden", false);
  }
  mount_board();
  layout();
  auto *search = box.get_by_id("search")->widget_as<InputWidget>();
  search->set_change_callback([this](const auto &s) { edit_search(s); });
  search->set_submit_callback([this](const auto &) { submit(); });
  for (auto id : {"dismiss", "smaller", "larger", "previous", "next", "photo-0", "photo-1", "photo-2",
                  "reload-stays", "hotel-list", "hotel-book", "actions-menu", "wallet-all", "wallet-next"})
    box.get_by_id(id)->on_click([this, id] { detail_action(id); });
  box.get_by_id("stay-map")->on_click([this] {
    if (detail_.open && detail_.stays() && !detail_.loadingMs)
      toggle_hotel_map();
  });
  box.get_by_id("stay-book")->on_click([this] {
    if (detail_.open && detail_.stays() && !detail_.loadingMs) {
      cancel_drag();
      reserve_hotel();
    }
  });
  box.set_event_callback([this](Element &el, const Event &e) {
    if (&el != e.target)
      return;
    if (e.type == EventType::KeyDown && dismiss_splash())
      return;
    if (detail_.active()) {
      // Leave activation and tab order to the native button dispatcher.
      if (el.widget_as<ButtonWidget>() &&
          (e.type == EventType::MouseWheel ||
           (e.type == EventType::KeyDown && e.key != KeyCode::Enter && e.key != KeyCode::KeypadEnter &&
            e.key != KeyCode::Space && e.key != KeyCode::Tab)))
        detail_input(e);
      return;
    }
    if (e.type == EventType::MouseDown && itinerary_.open() && &el != &get(Itinerary)) {
      itinerary_.close();
      refresh(Itinerary);
    }
    if (e.type == EventType::MouseDown || guide_swipe_.tracking())
      guide_pointer(e);
    if (el.element_id_text() == "board-nav" && (e.type == EventType::Change || e.type == EventType::Submit)) {
      const int index = el.widget_as<TabsWidget>()->active_index();
      box_->get_by_id("scroll")->set_scroll_offset(0, section_offsets_.at(index));
      if (selection_feedback && e.type == EventType::Change)
        selection_feedback();
      box_->invalidate();
    }
    if (e.type == EventType::Change && &el == &get(Flights)) {
      refresh(Pass);
      refresh(Phone);
    }
    if (e.type == EventType::Change && el.element_id_text() == "dropzone") {
      const bool empty = el.widget_as<DropzoneWidget>()->filename().empty();
      upload_end_ = empty ? 0 : input_ms_ + upload_duration;
      set_upload_progress(0);
      box_->get_by_id("upload-sample")->set_text(empty ? "护照首页.jpg" : "清除照片");
    }
    if (e.type == EventType::Change && el.element_id_text() == "board-dates") {
      stays_loaded_ = false;
      reserved_hotel_ = -1;
      locked_ = false;
      locking_ = 0;
      update_lock_button();
    }
    if ((e.type == EventType::MouseDown && e.button == MouseButton::Right) ||
        (e.type == EventType::KeyDown && e.key == KeyCode::F && !el.widget_as<InputWidget>())) {
      if (el.element_id_text() == "search")
        focus_panel(focus_ < 0 ? Explore : -1);
      for (auto *owner = &el; owner; owner = owner->parent_elem()) {
        for (auto tile : {Flights, Upload, Booking, Code}) {
          if (owner == &get(tile)) {
            focus_panel(focus_ < 0 ? tile : -1);
            return;
          }
        }
      }
    }
    if (e.type == EventType::KeyDown && e.key == KeyCode::Escape)
      back();
    if (e.type == EventType::KeyDown && e.key == KeyCode::K &&
        (e.mods & (int(KeyMod::Control) | int(KeyMod::Super)))) {
      if (dialog_ == TripDialog::Appearance)
        return;
      if (trip_open()) {
        if (dialog_ == TripDialog::None && !box_->bindings().inputs().boolean("viewing_photos")) {
          auto &inputs = box_->bindings().inputs();
          inputs.set_string("trip_query", "");
          inputs.set_bool("finding", true);
          box_->invalidate();
        }
        return;
      }
      box_->set_focus(box_->get_by_id("search"));
      constexpr float pad[4] = {8, 8, 8, 8};
      box_->get_by_id("scroll")->scroll_descendant_into_view(&get(Explore), pad, pad);
      edit_search(query_);
    }
  });
  box.get_by_id("scroll")->on_scroll([this](float, float) {
    if (hover_ >= 0) {
      hover_ = -1;
      refresh(Seats);
    }
  });
}

// At full width the five columns follow the proportions of the travel board.
// Narrow windows reflow whole panels, keeping the date picker and total
// together.
void Gallery::layout() {
  width_ = box_->viewport_width();
  height_ = box_->viewport_height();
  if (detail_.active()) {
    cancel_drag();
    if (lodging_parent_) {
      lodging_parent_->resize(width_, height_);
      lodging_parent_->showStop(width_, height_);
    }
    detail_.resize(width_, height_);
    detail_.showStop(width_, height_);
    detail_controls();
  }
  float bottom = 0;
  auto place = [&](Tile tile, float x, float y, float s) {
    const auto &p = panels[tile];
    scale_[tile] = s;
    bounds(get(tile), x, y, p.width * s, p.height * s);
    if (tile == Explore) {
      bounds(*box_->get_by_id("search"), x, y, 304 * s, 40 * s);
      const float actions = x + 216 * s, center = y + 80 * s;
      bounds(*box_->get_by_id("board-appearance"), actions - 52, center - 22, 44, 44);
      bounds(*box_->get_by_id("trip-open"), actions, center - 22, 76 * s, 44);
    }
    if (tile == Flights) {
      get(tile).set_custom_property("--flight-row", px(32.8f * s));
      get(tile).set_custom_property("--panel-font", px(9.5f * s));
    }
    if (tile == Upload || tile == Booking)
      get(tile).set_custom_property("--panel-font", px(12 * s));
    if (tile == Booking) {
      get(tile).set_custom_property("--price-size", px(21 * s));
      get(tile).set_custom_property("--long-price-size", px(15 * s));
      get(tile).set_custom_property("--step-size", px(16 * s));
      get(tile).set_custom_property("--caption-size", px(9 * s));
    }
    if (tile == Code) {
      get(Code).set_custom_property("--digit-size", px(17 * s));
      get(Code).set_custom_property("--caption-size", px(10 * s));
    }
    bottom = std::max(bottom, y + p.height * s);
    get(tile).mark_paint_dirty();
  };
  if (focus_ >= 0) {
    auto &panel = panels[focus_];
    // Center the panel together with the caption above it.
    float s = std::clamp(
        std::min((width_ - 56) / panel.width, (height_ - 72) / (panel.height + 28)), .2f, 3.f);
    place(Tile(focus_), (width_ - panel.width * s) / 2, (height_ - (panel.height - 28) * s) / 2, s);
    bottom = height_;
  } else if (width_ >= 1150) {
    constexpr float origin[] = {0, 274, 490, 826, 1210};
    constexpr float content = 1392;
    float s = std::min(1.45f, (width_ - 56) / content);
    float left = (width_ - content * s) / 2, top = std::max(24.f, (height_ - 810 * s) / 2);
    for (int c = 0; c < 5; ++c) {
      float space = 810, y = top;
      int count = 0;
      for (auto &p : panels)
        if (p.column == c) {
          space -= p.height;
          ++count;
        }
      for (int i = 0; i < Count; ++i)
        if (panels[i].column == c) {
          place(Tile(i), left + s * origin[c], y, s);
          y += s * (panels[i].height + space / (count - 1));
        }
    }
    bottom += top;
  } else {
    const int columns = width_ >= 960 ? 3 : width_ >= 650 ? 2 : 1;
    const float gutter = 16, column = (width_ - gutter * (columns + 1)) / columns;
    float y[3] = {gutter, gutter, gutter};
    constexpr Tile flow[] = {Explore,  Booking, Itinerary, Seats,  Flights, Upload,  Code,
                             Phone,    Route,   Hotel,     Pass,   Options, Weather, Party,
                             Currency, Help,    Actions,   Ticket, Bag,     Tags,    Coupon,
                             Rating,   Network, Alert,     Review};
    for (Tile t : flow) {
      int c = int(std::min_element(y, y + columns) - y);
      float s = std::max(.1f, std::min(t == Phone ? 1.53f : 1.7f, column / panels[t].width));
      if (columns == 1) {
        constexpr Tile sections[] = {Explore, Seats, Route, Options};
        for (size_t i = 0; i < section_offsets_.size(); ++i)
          if (t == sections[i])
            section_offsets_[i] = y[c] - gutter;
      }
      place(t, gutter + c * (column + gutter) + (column - panels[t].width * s) / 2, y[c], s);
      y[c] += panels[t].height * s + gutter;
    }
    bottom += gutter;
  }
  // Keep scroll-into-view and keyboard focus clear of the navigation.
  const float reserve = has_board_navigation() ? 84.f : 0.f;
  const float nav_width = std::min(410.f, width_ * .88f);
  auto &nav = *box_->get_by_id("board-nav");
  nav.set_custom_property("--nav-left", px((width_ - nav_width) / 2));
  nav.set_custom_property("--nav-width", px(nav_width));
  box_->get_by_id("scroll")->set_custom_property("--board-height", px(height_ - reserve));
  box_->get_by_id("board")->set_custom_property("--length", px(bottom));
  box_->invalidate();
}

Gallery::SavedView Gallery::save_view() const {
  const auto &v = detail_;
  const float y = previous_scroll_ > 0 ? previous_scroll_ : box_->get_by_id("scroll")->scroll_y();
  const auto &flights = *get(Flights).widget_as<DataTableWidget>();
  const auto theme = box_->bindings().inputs().string("appearance");
  return {y, std::min(clock_, 8074000.f), slide_, v.open ? v.origin : Count,
          v.image, v.pass, v.camera, seat_, flights.selected_row(), flights.sort_column(),
          confirmed_, flights.descending(), theme == "system" ? 0 : theme == "light" ? 1 : 2};
}

void Gallery::restore_view(const SavedView &state) {
  // Resolve the scroll extent before the first paint to avoid showing
  // the top of the board until the next business timer wakes the host.
  layout();
  if (state.scroll > 0) {
    box_->update_view(false);
    box_->get_by_id("scroll")->set_scroll_offset(0, state.scroll);
  }
  clock_ = input_ms_ = state.clock_ms;
  slide_ = state.slide;
  seat_ = state.seat;
  confirmed_ = state.confirmed;
  auto &flights = *get(Flights).widget_as<DataTableWidget>();
  if (state.sort_column >= 0)
    flights.sort_by(state.sort_column, state.descending);
  flights.set_text_value(state.flight_row < 0 ? "" : flights.row_at(state.flight_row).value);
  box_->bindings().inputs().set_string("appearance", state.appearance == 0 ? "system" :
                                                     state.appearance == 1 ? "light" : "dark");
  refresh(Seats);
  refresh(Pass);
  refresh(Phone);
  refresh(Explore);
  refresh(Party);
  if (state.page == Count)
    return;
  open_detail(state.page, state.image);
  detail_.transition = {1, 0};
  if (detail_.photo()) {
    detail_.camera = state.camera;
    detail_.camera.clamp(detail_.layout(width_, height_));
  } else if (state.page == Pass) {
    detail_.pass = state.pass;
    detail_.highlighted = std::max(0, state.pass);
    detail_.selected = {state.pass >= 0 ? 1. : 0., 0};
  }
  detail_controls();
  dirty_detail();
}

void Gallery::release_graphics() {
  sample_cover = {};
  upload_mesh = {};
  palettes_ = {};
  mesh_track_ = -1;
}

void Gallery::focus_panel(int tile) {
  auto &scroll = *box_->get_by_id("scroll");
  if (focus_ < 0)
    previous_scroll_ = scroll.scroll_y();
  focus_ = tile;
  auto show = [&](Element &el, int id) {
    bool visible = tile < 0 || tile == id;
    el.toggle_class("offstage", !visible);
    el.set_visible(visible);
  };
  for (int i = 0; i < Count; ++i)
    show(get(Tile(i)), i);
  show(*box_->get_by_id("search"), Explore);
  box_->set_focus(tile < 0 ? nullptr : &get(Tile(tile)));
  searching_ = false;
  layout();
  scroll.set_scroll_offset(0, 0);
}

int Gallery::editor() const {
  auto *el = box_->focused_element();
  if (el == box_->get_by_id("search"))
    return 1;
  if (el && el->widget_as<InputOtpWidget>())
    return 2;
  if (el && el->widget_as<CommandPaletteWidget>())
    return 4;
  return 0;
}
std::string Gallery::value() const {
  if (auto *el = box_->focused_element())
    if (auto *field = el->widget_as<InputWidget>())
      return field->text_value();
  return query_;
}
void Gallery::edit_search(std::string s) {
  query_ = s;
  searching_ = true;
  matches_.clear();
  for (int i = 0; i < 4; ++i) {
    auto &p = places[i];
    if (std::string(p.name).find(query_) != std::string::npos ||
        std::string(p.alias).find(lower(query_)) != std::string::npos)
      matches_.push_back(i);
  }
  match_ = 0;
  refresh(Explore);
  auto *input = box_->get_by_id("search")->widget_as<InputWidget>();
  if (input->text() != s) {
    input->set_text(s);
    input->set_cursor_pos(s.size());
  }
}
void Gallery::submit() {
  if (!searching_ || matches_.empty())
    return;
  slide(places[matches_[match_]].slide - slide_);
  box_->get_by_id("search")->widget_as<InputWidget>()->set_text("");
  query_.clear();
  searching_ = false;
  box_->set_focus(&get(Explore));
}
bool Gallery::trip_open() const {
  return box_ && !box_->bindings().inputs().boolean("trip_hidden");
}
bool Gallery::dismiss_splash() {
  if (box_->bindings().inputs().boolean("launch_hidden"))
    return false;
  box_->bindings().inputs().set_string("launch_run", "");
  box_->bindings().inputs().set_bool("launch_hidden", true);
  box_->invalidate();
  return true;
}

Gallery::BackTarget Gallery::back_target() const {
  const auto &inputs = box_->bindings().inputs();
  if (!inputs.boolean("launch_hidden")) return BackTarget::Launch;
  if (inputs.boolean("choosing_appearance")) return BackTarget::Appearance;
  if (trip_open()) return BackTarget::Trip;
  if (detail_.active()) return BackTarget::Detail;
  if (itinerary_.open()) return BackTarget::Reveal;
  if (searching_ || editor()) return BackTarget::Editor;
  if (focus_ >= 0) return BackTarget::Panel;
  if (hover_ >= 0) return BackTarget::Seat;
  if (boarding_ || notices_.count()) return BackTarget::Notices;
  return BackTarget::System;
}

bool Gallery::back() {
  const auto target = back_target();
  if (target == BackTarget::System) return false;
  if (target == BackTarget::Launch) return dismiss_splash();
  if (target == BackTarget::Appearance) {
    box_->bindings().inputs().set_string("appearance_run", "close");
    box_->invalidate();
    return true;
  }
  if (target == BackTarget::Trip) {
    auto &inputs = box_->bindings().inputs();
    if (inputs.boolean("reading")) {
      if (preview_start_) finish_back_preview(true);
      if (guide_swipe_.committing()) return true;
      if (guide_swipe_.tracking()) release_guide(true);
      inputs.set_string("guide_run", "close");
    } else if (inputs.boolean("viewing_photos")) {
      inputs.set_bool("viewing_photos", false);
    } else if (inputs.boolean("verifying")) {
      inputs.set_bool("verifying", false);
      inputs.set_string("code", "");
    } else if (inputs.boolean("finding")) {
      inputs.set_bool("finding", false);
      inputs.set_string("trip_query", "");
    } else if (inputs.boolean("dating")) {
      inputs.set_bool("dating", false);
    } else if (inputs.boolean("preparing")) {
      inputs.set_bool("preparing", false);
    } else if (inputs.string("price_open") == "true") {
      inputs.set_string("price_open", "false");
      box_->set_focus(box_->get_by_id("trip-reserve"));
    } else {
      inputs.set_bool("trip_hidden", true);
    }
    box_->invalidate();
    return true;
  }
  if (target == BackTarget::Detail) {
    if (!detail_.open)
      return true;
    if (detail_.stays() && (detail_.swipe.open() || detail_.drag == Detail::SwipeRow)) {
      cancel_drag();
      detail_.swipe.close();
    } else if (detail_.menu)
      detail_.menu = false;
    else if (detail_.origin == Pass && detail_.pass >= 0)
      detail_.pass = -1;
    else if (detail_.hotelMap && detail_.sheet.target() != 2) {
      toggle_hotel_map();
      return true;
    } else if (detail_.hotelMap)
      detail_.sheet.snap(1);
    else if (detail_.origin == Route && detail_.sheet.target() > 0)
      detail_.sheet.snap(0);
    else {
      close_detail();
      return true;
    }
    dirty_detail();
    return true;
  }
  if (target == BackTarget::Reveal) {
    itinerary_.close();
    refresh(Itinerary);
    return true;
  }
  if (target == BackTarget::Editor) {
    searching_ = false;
    box_->set_focus(nullptr);
    refresh(Explore);
  } else if (target == BackTarget::Panel)
    focus_panel(-1);
  else if (target == BackTarget::Seat) {
    hover_ = -1;
    refresh(Seats);
  } else if (target == BackTarget::Notices) {
    boarding_ = false;
    notices_.dismiss();
    refresh(Phone);
  }
  return true;
}

void Gallery::slide(int delta) {
  if (delta > 1)
    delta -= 3;
  if (delta < -1)
    delta += 3;
  offset_.position += delta;
  slide_ = (slide_ + delta + 3) % 3;
  refresh(Explore);
}
int Gallery::seat_at(float x, float y) const {
  int c = int(std::floor((x - 33) / 36.5f));
  int r = int(std::floor((y - 18 - (y > 101 ? 21 : 0)) / 27.f));
  if ((y > 98 && y < 120) || !available(r, c))
    return -1;
  return r * 8 + c;
}
void Gallery::notify() {
  gate_changed_ = true;
  boarding_ = false;
  notices_.start(3, clock_ - input_ms_);
  expanded_ = false;
  refresh(Phone);
}

bool Gallery::guide_can_swipe() const {
  const auto &inputs = box_->bindings().inputs();
  return inputs.boolean("reading") && inputs.string("guide_run") == "open" &&
         !preview_start_ && !guide_swipe_.committing();
}

bool Gallery::begin_back_preview(bool from_right) {
  if (back_target() != BackTarget::Trip || !guide_can_swipe()) return false;
  if (guide_swipe_.tracking()) release_guide(true);
  if (!guide_swipe_.begin(0, 1, input_ms_)) return false;
  preview_start_ = guide_swipe_.progress();
  // A system gesture can take over a returning page. Keep the visible
  // direction until it reaches rest to avoid jumping across the screen.
  if (*preview_start_ == 0)
    box_->get_by_id("guide-slide")->toggle_class("from-right", from_right);
  return true;
}

void Gallery::update_back_preview(float progress) {
  if (!preview_start_ || !std::isfinite(progress)) return;
  const float offset = std::clamp(progress, 0.f, 1.f) * (1 - *preview_start_);
  guide_swipe_.move(offset, input_ms_);
  box_->get_by_id("guide-gesture")->set_motion_input(guide_swipe_.progress());
}

void Gallery::finish_back_preview(bool commit) {
  if (!preview_start_) return;
  preview_start_.reset();
  auto &layer = *box_->get_by_id("guide-gesture");
  guide_swipe_.settle(commit, motion::spring_config(layer.computed_style()));
  box_->request_animation_frame();
}

bool Gallery::guide_swipe_at(float x, float y) const {
  if (!guide_can_swipe() || box_->get_by_id("guide-slide")->has_class("from-right")) return false;
  const auto &layer = *box_->get_by_id("guide-gesture");
  const float local = x - layer.absolute_x();
  // Leave room for system edge gestures and accept the left third of
  // the article below the toolbar. During a return the edge moves with it.
  return local >= 0 && local < layer.width() &&
         local <= layer.width() * (guide_swipe_.progress() + 1.f / 3.f) &&
         y >= layer.absolute_y() + 76 && y < layer.absolute_y() + layer.height();
}

void Gallery::release_guide(bool cancel) {
  auto &layer = *box_->get_by_id("guide-gesture");
  box_->release_mouse_capture(&layer);
  guide_swipe_.release(input_ms_, cancel, motion::spring_config(layer.computed_style()));
  box_->request_animation_frame();
}

void Gallery::guide_pointer(const Event &e) {
  if (preview_start_) return;
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left && guide_swipe_at(e.x, e.y)) {
    auto &layer = *box_->get_by_id("guide-gesture");
    if (guide_swipe_.begin(e.x, layer.width(), input_ms_)) {
      guide_start_x_ = e.x;
      guide_start_y_ = e.y;
      guide_drag_x_.reset();
      box_->set_mouse_capture(&layer);
      box_->set_focus(box_->get_by_id("guide-scroll"));
    }
  } else if (guide_swipe_.tracking() &&
             (e.type == EventType::MouseMove || e.type == EventType::MouseUp)) {
    const bool released = e.type == EventType::MouseUp;
    if (!guide_drag_x_) {
      // Match Android's initial slop and lock once. Curving down after
      // starting a horizontal swipe must not hand it back to the article.
      const float dx = e.x - guide_start_x_, dy = e.y - guide_start_y_;
      if (std::hypot(dx, dy) < 6) {
        if (released) release_guide(true);
        return;
      }
      if (std::abs(dy) > std::abs(dx)) {
        release_guide(true);
        return;
      }
    }
    // A final up can carry a new coordinate. A repeated one should not
    // replace the last velocity sample with a zero-length movement.
    if (!guide_drag_x_ || *guide_drag_x_ != e.x) {
      guide_drag_x_ = e.x;
      guide_swipe_.move(e.x, input_ms_);
      box_->get_by_id("guide-gesture")->set_motion_input(guide_swipe_.progress());
    }
    if (released) release_guide(false);
  }
}

Element *Gallery::scroll_viewport() const {
  const auto &inputs = box_->bindings().inputs();
  if (inputs.boolean("reading"))
    return inputs.string("guide_run") == "open" && !guide_swipe_.committing()
               ? box_->get_by_id("guide-scroll") : nullptr;
  return showing_detail() ? nullptr : box_->get_by_id("scroll");
}

bool Gallery::gestures_at(float x, float y) const {
  if (trip_open() && box_->bindings().inputs().boolean("reading"))
    return guide_swipe_at(x, y);
  if (showing_detail())
    return true;
  const auto &nav = *box_->get_by_id("board-nav");
  if (nav.is_effectively_visible() && x >= nav.absolute_x() && x < nav.absolute_x() + nav.width() &&
      y >= nav.absolute_y() && y < nav.absolute_y() + nav.height())
    return false; // Android sends a tap only after it rules out a vertical scroll.
  for (auto t : {Explore, Itinerary, Options, Phone, Route}) {
    if (focus_ >= 0 && focus_ != t)
      continue;
    const auto &el = get(t);
    float u = (x - el.absolute_x()) / scale_[t], v = (y - el.absolute_y()) / scale_[t];
    if (u < 0 || v < 0 || u >= panels[t].width || v >= panels[t].height)
      continue;
    if (t == Explore)
      return !searching_ && v >= 52 && v < 236;
    if (t == Options)
      return v >= 95;
    if (t == Phone)
      return notices_.count() && v > 103 && v < 250;
    if (t == Route)
      return map_detail_ && u >= 14 && u < 290 && v >= 6 && v < 148;
    return u >= 52 && v >= 40 && v < 260;
  }
  return false;
}
void Gallery::cancel_drag() {
  if (preview_start_) {
    finish_back_preview(false);
    return;
  }
  if (guide_swipe_.tracking()) {
    release_guide(true);
    return;
  }
  if (trip_open()) {
    // FocusOut releases native widget capture before Android sends its
    // synthetic offscreen MouseUp for ACTION_CANCEL or a second pointer.
    box_->set_focus(nullptr);
    return;
  }
  if (detail_.active()) {
    auto &v = detail_;
    v.sheet.end(input_ms_, true);
    if (v.stays()) {
      v.list.release(input_ms_, true);
      v.list.jump(v.list.offset());
      if (v.drag == Detail::SwipeRow)
        v.swipe.release(true);
    }
    v.drag = Detail::Idle;
    v.page = {};
    v.drop = {};
    dirty_detail();
  }
  if (drag_ >= 0)
    refresh(Tile(drag_));
  if (drag_ == Itinerary)
    itinerary_.cancel();
  drag_ = -1;
  displacement_ = 0;
}
bool Gallery::input(Tile t, const Event &e) {
  if (showing_detail())
    return true;
  const auto &el = get(t);
  float x = (e.x - el.absolute_x()) / scale_[t], y = (e.y - el.absolute_y()) / scale_[t];
  if (e.type == EventType::MouseDown && e.button == MouseButton::Right) {
    focus_panel(focus_ < 0 ? t : -1);
    return true;
  }
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::F) {
      focus_panel(focus_ < 0 ? t : -1);
      return true;
    }
    if (e.key == KeyCode::Escape)
      return back();
    if (t == Explore && (e.key == KeyCode::Right || e.key == KeyCode::Left)) {
      slide(e.key == KeyCode::Right ? 1 : -1);
      return true;
    }
    if (t == Itinerary && (e.key == KeyCode::Down || e.key == KeyCode::Up)) {
      itinerary_.rotate(e.key == KeyCode::Down);
      refresh(t);
      return true;
    }
    if (e.key == KeyCode::Enter || e.key == KeyCode::Space) {
      if (t == Phone)
        notify();
      else if (t == Seats)
        tap(t, 300, 218);
      else
        tap(t, panels[t].width / 2, panels[t].height / 2);
      refresh(t);
      return true;
    }
    return false;
  }
  if (t == Seats && (e.type == EventType::MouseMove || e.type == EventType::MouseLeave)) {
    int next = e.type == EventType::MouseLeave ? -1 : seat_at(x, y);
    if (hover_ != next) {
      hover_ = next;
      refresh(t);
    }
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    if (searching_ && t != Explore) {
      searching_ = false;
      refresh(Explore);
    }
    if (gestures_at(e.x, e.y)) {
      drag_ = t;
      origin_ = t == Explore ? x : y;
      initial_offset_ = float(offset_.position);
      if (t == Route) {
        map_press_x_ = x;
        map_start_x_ = map_x_;
        map_start_y_ = map_y_;
      }
      if (t == Itinerary)
        itinerary_.begin(x, y);
      refresh(t);
    }
    return true;
  }
  bool release = e.type == EventType::MouseUp && e.button == MouseButton::Left;
  if (drag_ == t && (release || e.type == EventType::MouseMove)) {
    float d = (t == Explore ? x : y) - origin_;
    bool click = std::abs(d) < 5;
    if (t == Itinerary) {
      if (itinerary_.drag(x, d, release) && selection_feedback)
        selection_feedback();
    } else if (t == Explore) {
      offset_ = {std::clamp(initial_offset_ + d / 304, -1.f, 1.f), 0};
      if (release && std::abs(d) > 48)
        slide(d < 0 ? 1 : -1);
    } else if (t == Route) {
      const float dx = x - map_press_x_;
      click = click && std::abs(dx) < 5;
      map_x_ = std::clamp(map_start_x_ + dx, -138.f, 138.f);
      map_y_ = std::clamp(map_start_y_ + d, -71.f, 71.f);
    } else if (t == Options) {
      budget_ = std::clamp(int(std::round((x - 12) / 16)) * 1000 + 1000, 1000, 11000);
    } else if (t == Phone) {
      displacement_ = std::min(0.f, d);
      if (release && d < -26)
        notices_.dismiss();
    }
    if (release) {
      cancel_drag();
      if (click && t != Itinerary)
        tap(t, x, y);
    }
    refresh(t);
    return true;
  }
  if (release && x >= 0 && y >= 0 && x < panels[t].width && y < panels[t].height) {
    tap(t, x, y);
    refresh(t);
    return true;
  }
  return false;
}

void Gallery::tap(Tile t, float x, float y) {
  switch (t) {
  case Pass:
    open_detail(Pass);
    break;
  case Route:
    if (y >= 148 || (!map_detail_ && !(x > 250 && y < 46))) {
      open_detail(Route);
      break;
    }
    if (x >= 14 && x < 290 && y >= 6 && y < 148) {
      map_detail_ = !map_detail_;
      // Keep the tapped location under the pointer during the zoom.
      if (map_detail_) {
        map_x_ = x > 250 && y < 46 ? 0 : 152 - x;
        map_y_ = x > 250 && y < 46 ? 0 : 77 - y;
      }
    }
    break;
  case Explore:
    if (searching_) {
      int index = int((y - 44) / 41);
      if (y >= 44 && index >= 0 && index < int(matches_.size())) {
        match_ = index;
        submit();
      } else
        searching_ = false;
    } else if (y < 48) {
      box_->set_focus(box_->get_by_id("search"));
      edit_search(query_);
    } else if (y >= 235)
      slide(std::clamp(int((x - 124) / 19), 0, 2) - slide_);
    else if (x > 45 && x < 259)
      open_detail(Explore, slide_);
    else
      slide(x < 152 ? -1 : 1);
    break;
  case Seats: {
    int spot = seat_at(x, y);
    if (spot >= 0) {
      seat_ = hover_ = spot;
      confirmed_ = false;
      refresh(Phone);
    } else if (y >= 196 && x > 230) {
      confirmed_ = true;
      hover_ = -1;
      notify();
    } else
      hover_ = -1;
    break;
  }
  case Phone:
    if (y < 43)
      boarding_ = !boarding_;
    else if (boarding_) {
      if (x < 91)
        boarding_ = false;
      else
        notify();
    } else if (notices_.count() && y < 255) {
      expanded_ = !expanded_;
    } else
      notify();
    break;
  case Help: {
    int top = 4;
    for (int i = 0; i < 3; ++i) {
      top += faq_ == i ? 56 : 30;
      if (y < top) {
        faq_ = i;
        break;
      }
    }
    break;
  }
  case Options:
    if (y < 33)
      trip_ = int(x / 62);
    else if (y < 89) {
      if (x > 144) {
        bell_ = !bell_;
        if (bell_)
          notify();
      } else
        direct_ = !direct_;
    }
    break;
  case Tags:
    preferences_ ^= 1 << std::clamp(int(x / 76), 0, 3);
    break;
  case Currency:
    exchange_ = !exchange_;
    break;
  case Ticket:
    try {
      box_->clipboard_port().write_text("K7Q2MX");
      feedback_ = "预订号已复制";
    } catch (...) {
      feedback_ = "K7Q2MX";
    }
    feedback_ms_ = 1500;
    break;
  case Actions:
    if (x >= 126) {
      open_detail(y < 62 ? Alert : Actions);
      detail_.returnTo = Actions;
      break;
    }
    if (y < 31) {
      locked_ = false;
      locking_ = 0;
      update_lock_button();
      auto *dates = box_->get_by_id("board-dates");
      box_->set_focus(dates);
      constexpr float pad[4] = {8, 8, 8, 8};
      box_->get_by_id("scroll")->scroll_descendant_into_view(dates, pad, pad);
    }
    if (y >= 93) {
      reset_flight();
      seat_ = 44;
      confirmed_ = false;
      refresh(Seats);
      refresh(Pass);
    }
    feedback_ = y < 31   ? "请重新选择日期"
                : y < 62 ? "行程摘要已生成"
                : y < 93 ? "已加入日历预览"
                         : "已重置航班";
    feedback_ms_ = 1800;
    refresh(Ticket);
    break;
  case Bag:
    if (y < 40 && x > 68)
      open_detail(Bag);
    else
      liked_ = !liked_;
    break;
  case Hotel:
    if (y >= 129) {
      open_detail(Actions);
      detail_.returnTo = Hotel;
    } else
      open_detail(Hotel, x < 230 ? 2 : (y < 70 ? 1 : 0));
    break;
  case Alert:
    if (y >= 44)
      open_detail(Alert);
    else
      alerts_ = !alerts_;
    break;
  case Network:
    network_ = !network_;
    break;
  case Rating:
    rating_ = std::clamp(int((x - 8) / 33) + 1, 1, 5);
    break;
  case Coupon:
    claimed_ = !claimed_;
    break;
  default:
    break;
  }
}

void Gallery::sync_board_navigation() {
  auto &nav = *box_->get_by_id("board-nav");
  const bool hide = !has_board_navigation() || searching_ || editor() || showing_detail();
  if (nav.has_class("offstage") != hide)
    nav.toggle_class("offstage", hide);
  if (hide)
    return;
  const float y = box_->get_by_id("scroll")->scroll_y();
  int index = 0;
  while (index + 1 < int(section_offsets_.size()) && y + 1 >= section_offsets_[index + 1])
    ++index;
  auto *tabs = nav.widget_as<TabsWidget>();
  if (tabs->active_index() != index) {
    tabs->set_active_index(index);
    nav.mark_paint_dirty();
  }
}

void Gallery::sync_appearance() {
  const auto mode = box_->bindings().inputs().string("appearance");
  const bool dark = mode == "dark" ||
                    (mode == "system" && box_->media_environment().prefers_dark_scheme);
  if (dark_ == dark)
    return;
  dark_ = dark;
  box_->get_by_id("stage")->set_attribute("data-theme", dark ? "dark" : "light");
  // NativeCanvasWidget caches its commands independently of CSS paint.
  for (const auto &panel : panels)
    box_->get_by_id(panel.id)->mark_paint_dirty();
  for (auto id : {"detail", "map-left", "map-right", "wallet-glass"})
    box_->get_by_id(id)->mark_paint_dirty();
  box_->invalidate();
}

const BoardPalette &Gallery::palette() const {
  const auto &style = box_->get_by_id("stage")->computed_style();
  const auto signature = style.variables_signature();
  if (!palette_signature_ || *palette_signature_ != signature) {
    auto token = [&](const char *key) {
      const auto c = style.get_variable_color(key, style.text_color);
      auto channel = [](float n) { return unsigned(std::clamp(n, 0.f, 1.f) * 255 + .5f); };
      return channel(c.r) << 16 | channel(c.g) << 8 | channel(c.b);
    };
    palette_ = {token("--mobile-canvas"), token("--mobile-surface"), token("--mobile-raised"),
                token("--mobile-well"), token("--mobile-line"), token("--mobile-ink"),
                token("--mobile-muted"), token("--board-subtitle"), token("--mobile-accent"),
                token("--mobile-primary"), token("--mobile-tint"), token("--mobile-selected"),
                token("--board-positive"), token("--board-positive-tint"), token("--mobile-danger"),
                dark_};
    palette_signature_ = signature;
  }
  return palette_;
}

void Gallery::sync_overlay_focus() {
  sync_appearance();
  auto &inputs = box_->bindings().inputs();
  const bool trip = trip_open();
  TripDialog next = TripDialog::None;
  if (inputs.boolean("choosing_appearance"))
    next = TripDialog::Appearance;
  else if (trip) {
    if (inputs.boolean("verifying"))
      next = TripDialog::Verify;
    else if (inputs.boolean("finding"))
      next = TripDialog::Places;
    else if (inputs.boolean("dating"))
      next = TripDialog::Dates;
    else if (inputs.boolean("preparing"))
      next = TripDialog::Extras;
  }
  // Two Back events can dismiss both a picker and its page before one frame.
  // Reconcile both owners before restoring focus, even when one disappeared.
  if (trip != trip_visible_ || next != dialog_) {
    auto inert = [&](const char *id, bool blocked) {
      auto &owner = *box_->get_by_id(id);
      if (blocked)
        owner.set_attribute("inert");
      else
        owner.remove_attribute("inert");
    };
    inert("scroll", trip || next == TripDialog::Appearance);
    inert("trip-phone", trip && next != TripDialog::None);
  }
  if (trip != trip_visible_) {
    trip_visible_ = trip;
    box_->set_focus(box_->get_by_id(trip ? "trip-back" : "trip-open"));
  }
  // The pricing controls remain mounted while sliding below the photo.
  auto *chrome = box_->get_by_id("trip-chrome");
  const bool viewing = trip_visible_ && inputs.boolean("viewing_photos");
  if (viewing != chrome->has_attribute("inert")) {
    if (viewing)
      chrome->set_attribute("inert");
    else
      chrome->remove_attribute("inert");
    if (trip_visible_)
      box_->set_focus(box_->get_by_id(viewing ? "trip-shrink" : "trip-enlarge"));
  }
  // The photo remains visible behind the reader. Only the top route
  // accepts input, including during an interrupted entrance or exit.
  auto *viewer = box_->get_by_id("trip-viewer");
  auto *reader = box_->get_by_id("guide-page");
  const bool reading = viewing && inputs.boolean("reading");
  if (reading != viewer->has_attribute("inert")) {
    auto *layer = box_->get_by_id("guide-gesture");
    box_->release_mouse_capture(layer);
    preview_start_.reset();
    guide_swipe_.reset();
    box_->get_by_id("guide-slide")->toggle_class("from-right", false);
    layer->set_motion_input(reading ? std::optional<float>{0} : std::nullopt);
    if (reading) {
      viewer->set_attribute("inert");
      auto *scroll = box_->get_by_id("guide-scroll");
      scroll->set_scroll_offset(0, 0);
      box_->set_focus(scroll);
    } else {
      viewer->remove_attribute("inert");
      if (viewing) box_->set_focus(box_->get_by_id("guide-open"));
    }
  }
  const bool leaving = reading && (guide_swipe_.committing() || inputs.string("guide_run") != "open");
  if (leaving && !reader->has_attribute("inert")) {
    reader->set_attribute("inert");
    box_->set_focus(nullptr);
  } else if (!leaving && reader->has_attribute("inert")) {
    reader->remove_attribute("inert");
  }
  // Keep the scrim and its owner in place until the exit group finishes.
  auto *card = box_->get_by_id("appearance-card");
  const bool closing = inputs.string("appearance_run") == "close";
  if (closing && !card->has_attribute("inert")) {
    card->set_attribute("inert");
    box_->set_focus(nullptr);
  } else if (!closing && card->has_attribute("inert")) {
    card->remove_attribute("inert");
  }
  if (next == dialog_)
    return;
  const bool opening = next != TripDialog::None;
  const auto current = opening ? next : dialog_;
  dialog_ = next;
  if (!trip_visible_) {
    if (current == TripDialog::Appearance)
      box_->set_focus(box_->get_by_id(opening ? "appearance-mode" : "board-appearance"));
    return;
  }
  const char *focus = opening ? "verify-code" : "trip-reserve";
  if (current == TripDialog::Places)
    focus = opening ? "trip-commands" : "trip-where";
  else if (current == TripDialog::Dates)
    focus = opening ? "trip-dates" : "trip-when";
  else if (current == TripDialog::Appearance)
    focus = opening ? "appearance-mode" : "trip-appearance";
  else if (current == TripDialog::Extras) {
    focus = opening ? "trip-flights" : "trip-extras";
    box_->get_by_id("trip-proof")->widget_as<DropzoneWidget>()->set_drag_over(false);
  }
  box_->set_focus(box_->get_by_id(focus));
}

int Gallery::advance(float ms, bool reduced, bool waking) {
  // An input that woke a sleeping host starts motion now. Only pre-existing
  // business timers should consume the elapsed idle interval.
  const float visual_ms = waking ? 0.f : ms;
  // Use an existing idle timer on the renderer's owner thread. Do not
  // delay a pending input, layout, splash or animation with a cold upload.
  if (waking && ms >= 200 && !box_->is_dirty() && !box_->needs_animation_frame() &&
      !box_->needs_widget_frame() && box_->bindings().inputs().boolean("launch_hidden"))
    prepare_idle_photo();
  if (width_ != box_->viewport_width() || height_ != box_->viewport_height()) {
    layout();
    if (editor() && !trip_open()) {
      constexpr float pad[4] = {8, 8, 8, 8};
      box_->get_by_id("scroll")->scroll_descendant_into_view(box_->focused_element(), pad, pad);
    }
  }
  if (focus_ < 0 && previous_scroll_ > 0 && box_->get_by_id("scroll")->can_scroll_y()) {
    box_->get_by_id("scroll")->set_scroll_offset(0, previous_scroll_);
    previous_scroll_ = 0;
  }
  if (editor() == 1 && !searching_)
    edit_search(query_);
  if (editor() != 1 && searching_ && box_->focused_element() != &get(Explore)) {
    searching_ = false;
    refresh(Explore);
  }
  sync_overlay_focus();
  const bool hide = searching_ || (focus_ >= 0 && focus_ != Explore) || detail_.active();
  for (auto id : {"trip-open", "board-appearance"}) {
    auto *launch = box_->get_by_id(id);
    if (launch->has_class("offstage") != hide)
      launch->toggle_class("offstage", hide);
  }
  reduced_motion_ = reduced;
  bool animating = advance_detail(visual_ms, reduced);
  if (guide_swipe_.settling()) {
    const bool done = guide_swipe_.advance(visual_ms, reduced);
    box_->get_by_id("guide-gesture")->set_motion_input(guide_swipe_.progress());
    animating |= guide_swipe_.settling();
    if (!guide_swipe_.settling() && !done)
      box_->get_by_id("guide-slide")->toggle_class("from-right", false);
    if (done) {
      // A zero-duration run delivers completion through the normal Toad
      // event queue, without executing scripts inside a render pass.
      box_->bindings().inputs().set_string("guide_run", "swiped");
      box_->invalidate();
    }
  }
  if (reduced) dismiss_splash();
  sync_board_navigation();
  if (detail_.menu != menu_visible_)
    detail_controls();
  const bool covered = trip_visible_ || detail_.covers_board();
  if (covered != board_covered_) {
    board_covered_ = covered;
    box_->get_by_id("scroll")->toggle_class("covered", covered);
  }
  animating |= advance_board(ms, visual_ms, reduced);
  input_ms_ = clock_;
  if (animating)
    return 0;
  const int idle = int(std::ceil(notices_.next_delay(editor() == 1 ? 500.f : 1000.f, expanded_)));
  return locking_ > 0 ? std::min(idle, int(std::ceil(locking_))) : idle;
}
} // namespace patterns
