#include "../gallery.h"
#include <gUIkits/core/presentation.h>
#include <cmath>

namespace patterns {
using namespace gUIkits;

bool Gallery::advance_board(float ms, float visual_ms, bool reduced) {
  // Clipped cards retain their last command list. Repaint once on re-entry.
  if (deferred_paint_.any() && !board_covered_) {
    for (int i = 0; i < Count; ++i)
      if (deferred_paint_[i] && in_view(Tile(i)))
        refresh(Tile(i));
  }
  bool animating = false;
  if (playing_) {
    played_ += ms / 1000;
    if (played_ >= 213)
      track(1);
    if (detail_.origin == Bag)
      dirty_detail();
    refresh(Bag);
    animating |= detail_.origin == Bag && !reduced;
  }
  animating |= update_mesh(visual_ms, reduced);
  auto settle = [&](motion::Spring &spring, double goal, Tile tile) {
    if (spring.position == goal && !spring.velocity)
      return;
    const auto config = motion::spring_config(get(tile).computed_style());
    spring.advance(visual_ms / 1000., goal, config.frequency, config.damping);
    if (reduced || !in_view(tile) ||
        (std::abs(goal - spring.position) < .001 && std::abs(spring.velocity) < .01))
      spring = {goal, 0};
    else
      animating = true;
    refresh(tile);
  };
  settle(map_zoom_, map_detail_ ? 2 : 1, Route);
  if (drag_ != Explore)
    settle(offset_, 0, Explore);
  if (itinerary_.advance(visual_ms, reduced || !in_view(Itinerary),
                         [&](motion::Spring &row, float goal) { settle(row, goal, Itinerary); })) {
    refresh(Itinerary);
    animating |= itinerary_.settling();
  }
  sync_booking();
  animating |= advance_deadlines(ms, reduced);
  settle(island_, boarding_ ? 1 : 0, Phone);
  settle(expand_, expanded_ ? 1 : 0, Phone);
  return animating;
}

void Gallery::resume_after(double elapsed_ms) {
  // All board deadlines expire within the initial 2 h 14 min 34 s countdown.
  // Never replay a backlog of frames, music, or touch samples after sleep.
  advance_deadlines(float(std::min(elapsed_ms, 8074000.)), reduced_motion_);
  input_ms_ = clock_;
}

bool Gallery::advance_deadlines(float ms, bool reduced) {
  bool animating = false;
  if (locking_ > 0) {
    locking_ = std::max(0.f, locking_ - ms);
    if (locking_ == 0) {
      locked_ = true;
      boarding_ = true;
      update_lock_button();
    }
  }
  // Only sample the simulated transfer when its progress can be seen.
  // A single deadline also handles a return after the upload finished.
  if (upload_end_ > 0 && in_view(Upload)) {
    const float remaining = upload_end_ - (clock_ + ms);
    if (remaining <= 0) {
      set_upload_progress(100);
      upload_end_ = 0;
    } else {
      set_upload_progress(int(100 * (1 - remaining / upload_duration)));
      animating = true;
    }
  }
  if (feedback_ms_ > 0) {
    feedback_ms_ -= ms;
    if (feedback_ms_ <= 0) {
      feedback_.clear();
      refresh(Ticket);
    }
  }
  const auto notice = notices_.advance(ms, reduced, expanded_);
  if (notice.changed) refresh(Phone);
  animating |= notice.animating && in_view(Phone);
  float old = clock_;
  clock_ += ms;
  if (old < 8074000.f && int(old / 1000) != int(clock_ / 1000))
    refresh(Party);
  if (editor() == 1 && int(old / 500) != int(clock_ / 500))
    refresh(Explore);
  return animating;
}
} // namespace patterns
