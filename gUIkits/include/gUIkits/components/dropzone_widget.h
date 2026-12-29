#pragma once

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <cstdint>
#include <functional>
#include <vector>

namespace gUIkits {

// The host retains the platform file handle. The widget only handles metadata.
class GUIKITS_API DropzoneWidget final : public Widget {
public:
  enum class Error { None, Name, Type, Size };
  explicit DropzoneWidget(std::string accept = "", std::int64_t max_bytes = 10000000,
                          std::string label = "", std::string locale = "en");
  const char *type_name() const override { return "DropzoneWidget"; }
  void set_browse_callback(std::function<void()> fn) { browse_ = std::move(fn); }
  void set_drag_over(bool over);
  bool offer(std::string name, std::int64_t bytes);
  void clear();
  const std::string &filename() const { return filename_; }
  std::int64_t bytes() const { return bytes_; }
  Error error() const { return error_; }
  bool needs_frame_update(const Element &) const override { return false; }
  bool wants_mouse_capture() const override { return pressed_; }
  bool handle_event(const Event &, Element &) override;
  bool paints_host_box() const override { return true; }
  void emit_render_commands(const Element &, RenderCommandList &) override;
  std::optional<UiActivatedItem> activated_item(const Element &, const Event &) const override;

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void open();
  void changed();
  std::function<void()> browse_;
  std::string label_, filename_, hint_;
  std::vector<std::string> extensions_;
  std::vector<size_t> boundaries_;
  std::int64_t limit_, bytes_ = 0;
  bool zh_, over_ = false, pressed_ = false;
  float x_ = 0, y_ = 0;
  Error error_ = Error::None;
};
} // namespace gUIkits
