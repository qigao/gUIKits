#include "itinerary.h"
#include "../drawing.h"

namespace patterns {
using namespace gUIkits;

void ItineraryCard::begin(float x, float y) {
  moving_ = target_ = std::clamp(int((y - 40) / row_height), 0, 3);
  row_x_ = x;
  if (revealed_row_ != moving_)
    reveal_ = interaction::SwipeReveal(65);
  revealed_row_ = moving_;
  if (open())
    moving_ = target_ = -1;
}

bool ItineraryCard::drag(float x, float dy, bool release) {
  const float dx = x - row_x_;
  if (!swiping_ && horizontal_drag() && std::abs(dx) > 5 && std::abs(dx) > std::abs(dy) &&
      std::abs(displacement_) < 5) {
    moving_ = target_ = -1;
    swiping_ = true;
    reveal_.begin();
  }
  if (swiping_) {
    reveal_.drag(dx);
    if (!release)
      return false;
    swiping_ = false;
    return reveal_.release(false);
  }
  if (moving_ < 0) {
    if (release) {
      if (std::abs(dy) < 5 && std::abs(dx) < 5 && x >= 219) {
        auto &done = done_[schedule_[revealed_row_]];
        done = !done;
      }
      close();
    }
    return false;
  }
  displacement_ = std::clamp(dy, -moving_ * row_height, (3 - moving_) * row_height);
  target_ = std::clamp(moving_ + int(std::round(dy / row_height)), 0, 3);
  if (release) {
    const int item = schedule_[moving_];
    const int step = moving_ < target_ ? 1 : -1;
    for (int i = moving_; i != target_; i += step)
      schedule_[i] = schedule_[i + step];
    schedule_[target_] = item;
    shifts_.fill({});
  }
  return false;
}

void ItineraryCard::cancel() {
  if (swiping_)
    reveal_.release(true);
  swiping_ = false;
  moving_ = target_ = -1;
  displacement_ = 0;
}

void ItineraryCard::rotate(bool down) {
  close();
  std::rotate(schedule_.begin(), schedule_.begin() + (down ? 3 : 1), schedule_.end());
}

void ItineraryCard::paint(RenderCommandList &out, Box &box, const BoardPalette &ui, float h) const {
  Draw d{out, box, ui};
  d.card(8, 0, 288, h, 16);
  d.text("第 2 天", 24, 23, 14, ui.ink, true);
  d.right("4 个安排", 280, 23, 11, ui.muted);
  constexpr const char *times[] = {"06:10", "09:30", "14:00", "18:30"};
  constexpr const char *titles[] = {"老街早餐", "海边骑车", "美术馆", "山顶看日出"};
  constexpr const char *sub[] = {"走路 6 分钟", "租车点在码头", "地铁 3 站", "缆车 5:40 首班"};
  constexpr Icon icons[] = {Coffee, Bike, Palette, Sunrise};
  constexpr unsigned shades[] = {orange, teal, purple, pink};
  auto row = [&](int index, float y, bool lifted) {
    const int id = schedule_[index];
    const float swipe = (!lifted && index == revealed_row_) ? reveal_.offset() : 0;
    if (swipe > 0) {
      out.save();
      out.clip_rounded_rect(64, y - 23, 218, 46, 12);
      d.rect(201, y - 23, 81, 46, 0, done_[id] ? 0x525760 : 0x087b5b);
      d.mid(done_[id] ? "撤销" : "完成", 250, y, 13, white, true);
      out.translate(-swipe, 0);
    }
    if (lifted) {
      out.save();
      out.translate(173, y);
      out.rotate(-1.7f);
      out.translate(-173, -y);
      d.card(61, y - 23, 226, 46, 12, ui.raised, 2);
    } else
      d.rect(64, y - 23, 218, 46, 12, ui.well);
    d.badge(done_[id] ? Check : icons[id], 87, y, 29, done_[id] ? green : shades[id]);
    d.text(titles[id], 111, y - 8, 12, ui.ink, true);
    d.text(sub[id], 111, y + 9, 10, ui.muted);
    d.icon(Grip, 268, y, 14, ui.muted, 0, 2.5f);
    if (lifted || swipe > 0)
      out.restore();
  };
  for (int i = 0; i < 4; ++i) {
    float y = 64 + i * row_height;
    d.text(times[i], 21, y, 11, ui.secondary, true);
    if (i != moving_)
      row(i, y + shifts_[i].position, false);
  }
  if (moving_ >= 0)
    row(moving_, 64 + moving_ * row_height + displacement_, true);
}
} // namespace patterns
