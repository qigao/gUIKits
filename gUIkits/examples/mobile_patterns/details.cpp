#include <gUIkits/interaction/swipe_reveal.h>
#include <gUIkits/motion/spring.h>
#include "gallery.h"
#include <gUIkits/components/button_widget.h>
#include <cmath>

namespace patterns {
using namespace gUIkits;
namespace {
constexpr const char *thumbnails[] = {"photo-0", "photo-1", "photo-2"};
}

void Gallery::dirty_detail() {
  box_->get_by_id("detail")->mark_paint_dirty();
  // Page changes refresh the two bars in detail_controls(). A pan only
  // moves the image. Zoom updates the caption at whole percentages.
  if (detail_.photo() && photo_zoom_label_ != detail_.zoom_percent()) {
    photo_zoom_label_ = detail_.zoom_percent();
    box_->get_by_id("photo-header")->mark_paint_dirty();
  }
}

void Gallery::use_styled_backdrops(bool enabled) {
  if (styled_backdrops_ == enabled)
    return;
  styled_backdrops_ = enabled;
  for (auto id : {"photo-header", "photo-strip"})
    box_->get_by_id(id)->toggle_class("frosted", enabled);
  detail_controls();
  dirty_detail();
}

void Gallery::detail_controls() {
  const auto &v = detail_;
  const bool visible = v.open && v.transition.position > .96;
  auto place = [&](const char *id, bool on, float x, float y, float w = 44, float h = 44) {
    auto &el = *box_->get_by_id(id);
    el.toggle_class("offstage", !on);
    el.set_visible(on);
    if (!on)
      return;
    auto prop = [&](const char *key, float a) {
      el.set_custom_property(key, std::to_string(a) + "px");
    };
    prop("--x", x);
    prop("--y", y);
    prop("--w", w);
    prop("--h", h);
    el.mark_paint_dirty();
  };
  place("detail", v.active(), 0, 0, width_, height_);
  const bool tools = styled_backdrops_ && visible && v.map() && !lodging_parent_;
  place("map-left", tools, 12, 12, v.hotelMap ? 147.f : 44.f);
  place("map-right", tools, width_ - 102, 12, 90);
  const bool menu_changed = menu_visible_ != v.menu;
  menu_visible_ = v.menu;
  const auto menu = v.menuFrame(width_, height_);
  place("wallet-glass", styled_backdrops_ && visible && v.menu, menu.x, menu.y, menu.w, menu.h);
  place("wallet-all", visible && v.menu, menu.x + 4, menu.y + 2, menu.w - 8, 46);
  place("wallet-next", visible && v.menu, menu.x + 4, menu.y + 52, menu.w - 8, 46);
  place("photo-header", visible && v.photo(), 9, 7, width_ - 18, 54);
  place("photo-strip", visible && v.photo(), 9, height_ - 75, width_ - 18, 58);
  place("dismiss", visible, 12, 12);
  auto &dismiss = *box_->get_by_id("dismiss");
  dismiss.toggle_class("disc", !v.photo() && !v.map());
  dismiss.toggle_class("inverse", v.photo() || v.origin == Bag);
  for (auto id : {"smaller", "larger"})
    box_->get_by_id(id)->toggle_class("inverse", v.photo());
  place("actions-menu", visible && v.origin == Pass, width_ - 56, 12);
  auto *trigger = box_->get_by_id("actions-menu");
  trigger->set_attribute("aria-expanded", v.menu ? "true" : "false");
  if (visible && menu_changed)
    box_->set_focus(v.menu ? box_->get_by_id("wallet-all") : trigger);
  place("larger", visible && (v.photo() || v.map()), width_ - 56, 12);
  place("smaller", visible && (v.photo() || v.map()), width_ - 102, 12);
  const float right = (width_ + std::min(width_ - 32, 480.f)) / 2;
  place("reload-stays", visible && v.origin == Actions && !v.hotelMap, width_ - 56, 12);
  auto *refresh = box_->get_by_id("reload-stays")->widget_as<ButtonWidget>();
  const bool loading = visible && v.stays() && v.loadingMs > 0;
  if (refresh->is_loading() != loading)
    refresh->set_loading(loading);
  const StayLayout stays(width_, height_);
  const bool ready = visible && v.stays() && !v.loadingMs;
  place("stay-map", ready, width_ - 148, 12, 84);
  place("stay-book", ready, stays.right - 130, stays.footer + 13, 130, 50);
  if (ready || v.hotelMap) {
    const bool booked = reserved_hotel_ == hotel_;
    auto &book = *box_->get_by_id(v.hotelMap ? "hotel-book" : "stay-book");
    book.toggle_class("saved", booked);
    book.set_text(booked ? "取消预订" : "模拟预订");
  }
  place("hotel-list", visible && v.hotelMap, 67, 12, 92);
  place("hotel-book", visible && v.hotelMap && v.sheet.height() >= 204, right - 132, height_ - 68,
        132, 50);
  place("previous", visible && v.photo(), 12, height_ - 68);
  place("next", visible && v.photo(), width_ - 56, height_ - 68);
  for (int i = 0; i < 3; ++i) {
    place(thumbnails[i], visible && v.photo(), width_ / 2 + (i - 1) * 56 - 26, height_ - 68, 52);
    if (visible && v.photo())
      box_->get_by_id(thumbnails[i])->set_attribute("aria-pressed", i == v.image ? "true" : "false");
  }
}

void Gallery::open_detail(Tile t, int index) {
  if (detail_.active())
    return;
  cancel_drag();
  detail_ = Detail{};
  detail_.origin = detail_.returnTo = t;
  detail_.image = index;
  if (t == Actions && !stays_loaded_)
    detail_.loadingMs = Detail::loadingDuration;
  detail_.open = true;
  if (detail_.photo())
    refresh(t); // Transfer painting of the selected thumbnail to the overlay.
  detail_.resize(width_, height_);
  detail_.showStop(width_, height_);
  box_->get_by_id("scroll")->set_attribute("inert");
  detail_controls();
  box_->set_focus(box_->get_by_id("detail"));
  dirty_detail();
}
void Gallery::close_detail() {
  auto &v = detail_;
  if (v.stays())
    cancel_drag();
  v.open = false;
  v.menu = false;
  v.drag = Detail::Idle;
  if (lodging_parent_) {
    auto &parent = *lodging_parent_;
    if (hotel_ != v.image) {
      parent.stop = hotel_ = v.image;
      parent.showStop(width_, height_);
    }
    if (parent.stays() && parent.listAnchor != v.image)
      StayLayout(width_, height_).reveal(parent.list, hotel_);
    if (parent.hotelMap && parent.sheet.scroll() > 0) {
      parent.sheet.snap(2);
      parent.sheet.advance(0, true);
    }
  }
  detail_controls();
  dirty_detail();
}
Frame Gallery::source_frame() const {
  if (lodging_parent_)
    return room_frame(*lodging_parent_, detail_.image);
  const auto t = detail_.origin;
  const auto &el = get(t);
  float s = scale_[t];
  Frame f = {0, 0, panels[t].width, panels[t].height};
  if (t == Explore)
    f = {0, 52, 304, 184};
  if (t == Route)
    f = {14, 6, 276, 142};
  if (t == Hotel)
    f = Frame::hotel_thumbnail(detail_.image);
  return {el.absolute_x() + s * f.x, el.absolute_y() + s * f.y, s * f.w, s * f.h};
}
bool Gallery::advance_detail(float ms, bool reduced) {
  auto &v = detail_;
  if (!v.active())
    return false;
  bool changed = false;
  auto settle = [&](motion::Spring &s, double goal, double rate) {
    if (s.position == goal && !s.velocity)
      return;
    changed = true;
    s.advance(ms / 1000., goal, rate, 1);
    if (reduced || std::abs(s.position - goal) < .001)
      s = {goal, 0};
  };
  bool controls = v.transition.position > .96;
  settle(v.transition, v.open ? 1 : 0, 24);
  if (!v.open && v.transition.position == 0) {
    if (lodging_parent_) {
      v = *lodging_parent_;
      lodging_parent_.reset();
      detail_controls();
      box_->set_focus(box_->get_by_id("detail"));
      dirty_detail();
      return true;
    }
    auto from = v.returnTo;
    v = Detail{};
    detail_controls();
    box_->get_by_id("scroll")->remove_attribute("inert");
    box_->set_focus(&get(from));
    refresh(from);
    return false;
  }
  if (controls != (v.transition.position > .96))
    detail_controls();
  if (v.open && v.loadingMs > 0) {
    v.loadingMs = reduced ? 0 : std::max(0.f, v.loadingMs - ms);
    stays_loaded_ = v.loadingMs == 0;
    if (stays_loaded_)
      detail_controls();
    changed = true;
  }
  if (v.stays() && v.open) {
    changed |= v.list.advance(ms, reduced);
    changed |= v.swipe.advance(ms, reduced);
  }
  if (v.origin == Route && v.open && v.routeProgress < 1) {
    v.routeProgress = reduced ? 1 : std::min(1.f, v.routeProgress + ms / 1850);
    changed = true;
  }
  const bool bookVisible = v.sheet.height() >= 204;
  if (v.sheet.advance(ms, reduced)) {
    if (v.hotelMap && bookVisible != (v.sheet.height() >= 204))
      detail_controls();
    v.camera.clamp(v.layout(width_, height_));
    v.showStop(width_, height_);
    changed = true;
  }
  settle(v.selected, v.pass >= 0 ? 1 : 0, 26);
  if (v.drag != Detail::Page)
    settle(v.page, 0, 28);
  if (v.drag != Detail::Dismiss && v.drag != Detail::Card && v.open)
    settle(v.drop, 0, 27);
  if (v.origin == Pass && v.drag == Detail::Pending && !v.menu) {
    v.held += ms;
    if (v.held >= 490) {
      v.drag = Detail::Held;
      v.menu = true;
      v.pass = v.highlighted;
      if (selection_feedback)
        selection_feedback();
      changed = true;
    }
  }
  if (changed)
    dirty_detail();
  // Keep sampling the hold timer without painting an unchanged ticket.
  return changed || (v.origin == Pass && v.drag == Detail::Pending && !v.menu);
}

bool Gallery::pinch(float x, float y, float factor, float dx, float dy) {
  auto &v = detail_;
  if (!v.open || v.origin == Pass || v.extra() || !(factor > 0) || !std::isfinite(factor))
    return false;
  if (v.map() && y >= height_ - v.sheet.height())
    return false;
  const auto before = v.camera;
  v.camera.magnify(v.layout(width_, height_), v.photo() ? 5 : 3, x, y, factor, dx, dy);
  if (v.camera.zoom == 1)
    v.showStop(width_, height_);
  v.lastTap = -1000;
  if (before.zoom != v.camera.zoom || before.panX != v.camera.panX || before.panY != v.camera.panY)
    dirty_detail();
  return true;
}

void Gallery::reload_stays() {
  auto &v = detail_;
  if (!v.open || !v.stays() || v.loadingMs > 0)
    return;
  v.swipe = interaction::SwipeReveal(StayLayout::action);
  v.loadingMs = Detail::loadingDuration;
  stays_loaded_ = false;
  detail_controls();
  dirty_detail();
}

void Gallery::detail_action(const std::string &id) {
  auto &v = detail_;
  if (!v.open)
    return;
  if (id == "dismiss") {
    close_detail();
    return;
  }
  if (id == "reload-stays" && v.stays()) {
    cancel_drag();
    reload_stays();
    return;
  }
  if (id == "hotel-list" && v.hotelMap) {
    toggle_hotel_map();
    return;
  }
  if (id == "hotel-book" && v.hotelMap) {
    reserve_hotel();
    return;
  }
  if (id == "larger" || id == "smaller") {
    pinch(width_ / 2, v.photo() ? height_ / 2 : v.mapHeight(height_) / 2,
          id == "larger" ? 1.6f : 1 / 1.6f, 0, 0);
    return;
  } else if (id == "actions-menu" && v.origin == Pass) {
    v.menu = !v.menu;
    if (v.menu)
      v.pass = v.highlighted;
  } else if (v.menu && (id == "wallet-all" || id == "wallet-next")) {
    v.menu = false;
    if (id == "wallet-all")
      v.pass = -1;
    else
      v.pass = v.highlighted = (v.highlighted + 1) % 3;
  } else if (v.photo()) {
    if (id == "previous" || id == "next") {
      const int step = id == "next" ? 1 : -1;
      v.image = (v.image + step + 3) % 3;
      v.page.position += step * width_;
    } else {
      for (int i = 0; i < 3; ++i)
        if (id == thumbnails[i])
          v.image = i;
      v.page = {};
    }
    if (!lodging_parent_) {
      if (v.origin == Explore) {
        slide_ = v.image;
        offset_ = {};
      }
      refresh(v.origin);
    }
    detail_controls();
    v.resetZoom();
    v.lastTap = -1000;
  }
  dirty_detail();
}
void Gallery::detail_tap(float x, float y) {
  auto &v = detail_;
  if (v.photo()) {
    if (input_ms_ - v.lastTap < 310 && std::hypot(x - v.tapX, y - v.tapY) < 28) {
      if (v.camera.zoom > 1)
        v.resetZoom();
      else
        pinch(x, y, 2.6f, 0, 0);
      v.lastTap = -1000;
    } else {
      v.lastTap = input_ms_;
      v.tapX = x;
      v.tapY = y;
      return;
    }
  } else if (v.hotelMap) {
    hotel_map_tap(x, y);
  } else if (v.origin == Route) {
    const float top = height_ - v.sheet.height();
    if (y >= top) {
      const float local = y - top;
      if (local < 50)
        v.sheet.snap((v.sheet.target() + 1) % 3);
      else if (local < 128) {
        v.stop = x < width_ / 2 ? 0 : 1;
        v.resetZoom();
        v.sheet.snap(1);
      } else if (local + v.sheet.scroll() <= 300) {
        v.stop = local + v.sheet.scroll() < 210 ? 0 : 1;
        v.resetZoom();
      }
    } else {
      auto f = v.viewport(width_, height_);
      for (int i = 0; i < 2; ++i) {
        float px = f.x + f.w * stops[i].x / 276, py = f.y + f.h * stops[i].y / 142;
        if (std::abs(x - px) < 40 && std::abs(y - py) < 34) {
          v.stop = i;
          v.sheet.snap(1);
          v.resetZoom();
          if (selection_feedback)
            selection_feedback();
          break;
        }
      }
    }
    v.showStop(width_, height_);
  } else if (v.menu) {
    v.menu = false;
  } else if (v.pass >= 0)
    v.pass = -1;
  else if (y >= v.stackY(height_) - 6 &&
           std::abs(x - width_ / 2) < v.cardWidth(width_, height_) / 2) {
    v.pass = v.highlighted = v.hitPass(y, height_);
    if (selection_feedback)
      selection_feedback();
  }
  dirty_detail();
}

bool Gallery::detail_input(const Event &e) {
  auto &v = detail_;
  if (!v.open)
    return true;
  if (v.extra() && e.key != KeyCode::Escape)
    return extra_input(e);
  const float x = e.x, y = e.y;
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Escape)
      return back();
    if (e.key == KeyCode::Equal || e.key == KeyCode::Minus) {
      detail_action(e.key == KeyCode::Equal ? "larger" : "smaller");
      return true;
    }
    if (e.key == KeyCode::Enter || e.key == KeyCode::Space) {
      if (v.map())
        v.sheet.snap((v.sheet.target() + 1) % 3);
      else if (v.origin == Pass) {
        v.menu = false;
        v.pass = v.pass < 0 ? v.highlighted : -1;
      } else if (v.camera.zoom > 1)
        v.resetZoom();
      else
        detail_action("larger");
    }
    const int step = e.key == KeyCode::Left || e.key == KeyCode::Up      ? -1
                     : e.key == KeyCode::Right || e.key == KeyCode::Down ? 1
                                                                         : 0;
    if (step) {
      if (v.menu) {
        const bool first = box_->focused_element() == box_->get_by_id("wallet-all");
        box_->set_focus(box_->get_by_id(first ? "wallet-next" : "wallet-all"));
      } else if (v.photo())
        detail_action(step > 0 ? "next" : "previous");
      else if (v.origin == Pass) {
        v.highlighted = (v.highlighted + 3 + step) % 3;
        if (v.pass >= 0)
          v.pass = v.highlighted;
      } else if (e.key == KeyCode::Up || e.key == KeyCode::Down)
        v.sheet.snap(v.sheet.target() - step);
      else if (v.hotelMap)
        select_hotel((hotel_ + 3 + step) % 3);
      else {
        v.stop = 1 - v.stop;
        v.resetZoom();
        v.showStop(width_, height_);
      }
    }
    dirty_detail();
    return e.key != KeyCode::Tab;
  }
  if (e.type == EventType::MouseWheel) {
    if (v.map() && y >= height_ - v.sheet.height()) {
      v.sheet.snap(v.sheet.target() + (e.delta_y < 0 ? 1 : -1));
      dirty_detail();
    } else
      pinch(x, y, e.delta_y > 0 ? 1.25f : .8f, 0, 0);
    return true;
  }
  if (e.type == EventType::MouseDown) {
    if (e.button != MouseButton::Left)
      return back();
    v.drag = Detail::Pending;
    v.startX = x;
    v.startY = y;
    v.held = 0;
    v.initialX = v.camera.panX;
    v.initialY = v.camera.panY;
    if (v.map() && y >= height_ - v.sheet.height())
      v.sheet.begin(y, input_ms_, y < height_ - v.sheet.height() + 48);
    if (v.origin == Pass && v.pass < 0 && !v.menu)
      v.highlighted = v.hitPass(y, height_);
    if (v.map())
      dirty_detail();
    return true;
  }
  const bool up = e.type == EventType::MouseUp;
  if ((!up && e.type != EventType::MouseMove) || v.drag == Detail::Idle)
    return false;
  const float dx = x - v.startX, dy = y - v.startY;
  if (v.drag == Detail::Pending && std::hypot(dx, dy) > 6) {
    if (v.map())
      v.drag = v.startY >= height_ - v.sheet.height() ? Detail::Sheet : Detail::Map;
    else if (v.photo())
      v.drag = v.camera.zoom > 1             ? Detail::Pan
               : std::abs(dx) > std::abs(dy) ? Detail::Page
                                             : Detail::Dismiss;
    else
      v.drag = Detail::Card;
    v.lastTap = -1000;
  }
  const auto previous = v.camera;
  const double page = v.page.position, drop = v.drop.position;
  switch (v.drag) {
  case Detail::Sheet: {
    const bool bookVisible = v.sheet.height() >= 204;
    v.sheet.move(y, input_ms_);
    if (v.hotelMap && bookVisible != (v.sheet.height() >= 204))
      detail_controls();
  }
    v.camera.clamp(v.layout(width_, height_));
    v.showStop(width_, height_);
    if (up)
      v.sheet.end(input_ms_);
    break;
  case Detail::Map:
  case Detail::Pan:
    v.camera.panX = v.initialX + dx;
    v.camera.panY = v.initialY + dy;
    v.camera.clamp(v.layout(width_, height_));
    break;
  case Detail::Page:
    v.page = {std::clamp(dx, -width_, width_), 0};
    if (up && std::abs(dx) > width_ * .17f)
      detail_action(dx < 0 ? "next" : "previous");
    break;
  case Detail::Dismiss:
    v.drop = {dy, 0};
    if (up && std::abs(dy) > std::min(100.f, .15f * height_))
      close_detail();
    break;
  case Detail::Card:
    if (v.pass >= 0) {
      v.drop = {std::max(dy, 0.f), 0};
      if (up && dy > 72) {
        v.pass = -1;
        v.menu = false;
      }
    }
    break;
  case Detail::Pending:
    if (up) {
      v.sheet.end(input_ms_, true);
      detail_tap(x, y);
    }
    break;
  default:
    break;
  }
  if (up)
    v.drag = Detail::Idle;
  if (v.map() || page != v.page.position || drop != v.drop.position ||
      previous.panX != v.camera.panX || previous.panY != v.camera.panY)
    dirty_detail();
  return true;
}
} // namespace patterns
