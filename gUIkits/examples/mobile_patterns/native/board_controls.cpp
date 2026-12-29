#include "../gallery.h"
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/components/picker_widgets.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/core/box.h>

namespace patterns {
using namespace gUIkits;

void Gallery::mount_board() {
  reset_flight();
  for (auto id : {"dropzone", "trip-proof"}) {
    auto &zone = *box_->get_by_id(id)->widget_as<DropzoneWidget>();
    zone.set_browse_callback([this] {
      if (choose_file)
        choose_file();
      else
        file(preparing() ? "示例凭证.jpg" : "护照首页.jpg", 357824);
    });
  }
  box_->get_by_id("upload-sample")->on_click([this] {
    auto &zone = *box_->get_by_id("dropzone")->widget_as<DropzoneWidget>();
    if (zone.filename().empty())
      zone.offer("护照首页.jpg", 357824);
    else
      zone.clear();
  });
  box_->get_by_id("board-lock")->on_click([this] { lock_price(); });
}

void Gallery::reset_flight() {
  get(Flights).widget_as<DataTableWidget>()->set_text_value("LK 207");
  refresh(Pass);
  refresh(Phone);
}

const std::string &Gallery::flight_number() const {
  return get(Flights).widget_as<DataTableWidget>()->text_value();
}

void Gallery::file(std::string name, long long bytes) {
  box_->get_by_id(preparing() ? "trip-proof" : "dropzone")
      ->widget_as<DropzoneWidget>()->offer(std::move(name), bytes);
}

void Gallery::set_upload_progress(int percent) {
  auto &bar = *box_->get_by_id("upload-progress");
  auto &widget = *bar.widget_as<ProgressBarWidget>();
  if (widget.value() == percent)
    return;
  widget.set_value(float(percent));
  bar.toggle_class("complete", percent == 100);
  box_->get_by_id("upload-percent")->set_text(std::to_string(percent) + "%");
}

int Gallery::nights() const {
  return box_->get_by_id("board-dates")->widget_as<DateRangeWidget>()->nights();
}

std::string Gallery::stay_dates() const {
  auto dates = box_->get_by_id("board-dates")->widget_as<DateRangeWidget>()->interval();
  dates[7] = dates[18] = '/';
  return dates.substr(5, 5) + " – " + dates.substr(16, 5);
}

void Gallery::lock_price() {
  if (locking_ > 0 || choosing_)
    return;
  if (locked_)
    locked_ = false;
  else
    locking_ = 820 + input_ms_ - clock_;
  update_lock_button();
}

void Gallery::sync_booking() {
  const auto &count = box_->bindings().inputs().string("board_count");
  const bool picking = box_->get_by_id("board-dates")->widget_as<DateRangeWidget>()->picking_end();
  if (people_ != count || picking != choosing_) {
    if (people_ != count) {
      stays_loaded_ = false;
      reserved_hotel_ = -1;
    }
    people_ = count;
    choosing_ = picking;
    locking_ = 0;
    locked_ = false;
    update_lock_button();
  }
}

void Gallery::update_lock_button() {
  auto &button = *box_->get_by_id("board-lock");
  button.toggle_class("saved", locked_);
  const char *text = choosing_ ? "选择返程" : locked_ ? "已锁定" : locking_ > 0 ? "锁定中…" : "锁定价格";
  if (button.text() != text)
    button.set_text(text);
}
} // namespace patterns
