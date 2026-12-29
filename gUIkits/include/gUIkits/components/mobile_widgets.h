#pragma once

#include <gUIkits/export.h>
#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/spring.h>
#include <array>
#include <gUIkits/interaction/snap_sheet.h>
#include <gUIkits/core/widget.h>
#include <gUIkits/components/input_widget.h>
#include <string>
#include <vector>

namespace gUIkits {

// Images are cropped with one common aspect ratio. Selection and the
// on:change payload are zero-based. A gesture commits at most one move.
class GUIKITS_API CarouselWidget final : public Widget, public TextValueWidget {
public:
  explicit CarouselWidget(std::vector<std::string> images, float aspect = 1.6f, int index = 0);
  const char *type_name() const override { return "CarouselWidget"; }
  int index() const { return index_; }
  std::optional<float> motion_progress() const override {
    if (images_.size() < 2) return 0.f;
    const double page = index_ - offset_.position;
    return static_cast<float>(std::clamp(page / (images_.size() - 1), 0., 1.));
  }
  void select(int index);
  const std::string &text_value() const override { return page_; }
  void set_text_value(const std::string &value) override;
  TextValueObserverId add_edit_observer(EditObserver observer) override {
    return add_change_observer(std::move(observer));
  }
  bool remove_edit_observer(TextValueObserverId id) override { return remove_change_observer(id); }
  bool wants_mouse_capture() const override { return pressed_; }
  bool handle_event(const Event &, Element &) override;
  void update(float, Element &) override;
  bool needs_frame_update(const Element &) const override;
  void emit_render_commands(const Element &, RenderCommandList &) override;

protected:
  void build_semantic_tree() override;
  void sync_host_semantics() override;

private:
  std::vector<std::string> images_;
  float aspect_, start_x_ = 0, start_y_ = 0, start_offset_ = 0;
  int index_;
  std::string page_;
  bool pressed_ = false;
  motion::Spring offset_;
  motion::SpringConfig spring_;
  motion::DragVelocity speed_;
};

// Three viewport-relative snap points. Anchor the auto-height host with bottom: 0.
class GUIKITS_API BottomSheetWidget final : public Widget {
public:
  explicit BottomSheetWidget(std::string points = "25%,50%,90%", int index = 1);
  const char *type_name() const override { return "BottomSheetWidget"; }
  int index() const { return sheet_.target(); }
  std::optional<float> motion_progress() const override {
    if (viewport_ <= 0) return (points_[index()] - points_[0]) / (points_[2] - points_[0]);
    return sheet_.progress();
  }
  void snap(int index);
  std::optional<float> preferred_auto_height(const Element&) const override;
  bool wants_mouse_capture() const override { return pressed_; }
  bool handle_event(const Event &, Element &) override;
  bool needs_frame_update(const Element &) const override;
  void update(float, Element &) override;
  void emit_render_commands(const Element &, RenderCommandList &) override;

protected:
  void build_semantic_tree() override;
  void sync_host_semantics() override;

private:
  void resize(Element &);
  void publish_height(Element &);
  void commit(int previous);
  std::array<float, 3> points_{};
  interaction::SnapSheet sheet_;
  motion::SpringConfig spring_;
  float viewport_ = 0, start_y_ = 0, height_ = -1;
  bool pressed_ = false, moving_ = false, dragged_ = false;
};

// Bind the numeric display string through bind:text. Separators stay
// stationary while changed digits slide in individually.
class GUIKITS_API NumberFlowWidget final : public Widget {
public:
  explicit NumberFlowWidget(float duration_ms = 260);
  const char *type_name() const override { return "NumberFlowWidget"; }
  bool needs_frame_update(const Element &) const override;
  void update(float, Element &) override;
  void emit_render_commands(const Element &, RenderCommandList &) override;

private:
  void sample(const Element &);
  std::string from_, to_;
  float duration_, age_ = 0;
  int direction_ = 1;
};
// One editable value and one focus stop. The slot layout never splits the
// backing editor, so pasting and selecting a whole code are single edits.
class GUIKITS_API InputOtpWidget final : public InputWidget {
public:
  explicit InputOtpWidget(int length = 6);
  const char *type_name() const override { return "InputOtpWidget"; }
  int length() const { return length_; }
  void set_text_value(const std::string &value) override;
  bool handle_event(const Event &, Element &) override;
  void emit_render_commands(const Element &, RenderCommandList &) override;
  void get_caret_rect(const Element &, float &, float &, float &, float &) const override;
  bool measure_intrinsic_size(const Element &, float, float, float &, float &) const override;

private:
  void build_semantic_tree() override;
  int length_;
};

// Text contains one label per line. on:change carries the full reordered
// string so a controller can persist it without translating row indices.
class GUIKITS_API SortableListWidget final : public Widget {
public:
  const char *type_name() const override { return "SortableListWidget"; }
  bool wants_mouse_capture() const override { return source_ >= 0; }
  bool handle_event(const Event &, Element &) override;
  void emit_render_commands(const Element &, RenderCommandList &) override;
  bool needs_frame_update(const Element &) const override { return moving_; }
  void update(float, Element &) override;

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void sample(const Element &);
  void move(float y, Element &);
  void commit(int from, int to, Element &);
  void cancel(Element &);
  int destination(int i) const;
  std::string value_;
  std::vector<std::string> rows_;
  std::vector<motion::Spring> offsets_;
  int active_ = 0, source_ = -1, target_ = -1;
  float grab_ = 0, top_ = 0;
  bool moving_ = false;
};
} // namespace gUIkits
