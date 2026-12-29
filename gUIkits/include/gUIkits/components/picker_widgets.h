#pragma once

#include <gUIkits/export.h>
#include <gUIkits/components/calendar_widget.h>
#include <gUIkits/components/input_widget.h>
#include <optional>

namespace gUIkits {

// bind:value edits the query. on:submit emits a stable result ID.
class GUIKITS_API CommandPaletteWidget final : public InputWidget {
public:
  struct Command {
    std::string value, label, keywords, hint;
    std::string src;
    float aspect = 1;
  };
  explicit CommandPaletteWidget(std::vector<Command> commands, std::string placeholder = "Search",
                                std::string empty = "No results");
  const char *type_name() const override { return "CommandPaletteWidget"; }
  bool handle_event(const Event &, Element &) override;
  bool wants_mouse_capture() const override { return pressed_ >= 0; }
  void emit_render_commands(const Element &, RenderCommandList &) override;
  void get_caret_rect(const Element &, float &, float &, float &, float &) const override;
  void set_text_value(const std::string &) override;
  size_t match_count() const { return results_.size(); }

private:
  void build_semantic_tree() override;
  float caret_advance(const Element &) const;
  void filter();
  void reveal(int visible);
  void choose(int index);
  std::vector<Command> commands_;
  std::vector<int> results_;
  std::string empty_;
  int active_ = 0, first_ = 0, pressed_ = -1, initial_first_ = 0;
  float press_y_ = 0;
  bool scrolled_ = false, thumbnails_ = false;
};

// A range is [arrival, departure). Only the second, valid date commits.
// on:change carries the ISO interval and item metadata for both ends and nights.
class GUIKITS_API DateRangeWidget final : public Widget {
public:
  explicit DateRangeWidget(std::string minimum, std::string maximum, int max_nights = 0,
                           std::string locale = "en");
  const char *type_name() const override { return "DateRangeWidget"; }
  bool handle_event(const Event &, Element &) override;
  bool wants_mouse_capture() const override { return pressed_ != 0; }
  bool needs_frame_update(const Element &) const override { return false; }
  void emit_render_commands(const Element &, RenderCommandList &) override;
  std::optional<UiActivatedItem> activated_item(const Element &, const Event &) const override;
  // Set the committed interval and initial month without emitting a user change.
  void set_interval(const std::string &arrival, const std::string &departure);
  int nights() const;
  Date cursor() const { return cursor_; }
  bool picking_end() const { return anchor_.has_value(); }
  std::string interval() const;

protected:
  void build_semantic_tree() override;
  void sync_host_semantics() override;

private:
  int hit_test(const Event &, const Element &) const;
  void navigate_month(int delta);
  bool allowed(Date day) const;
  void pick(Date day);
  Date min_, max_, cursor_;
  int max_nights_;
  int pressed_ = 0; // Day of month, -1 for previous, -2 for next.
  bool chinese_;
  std::optional<Date> anchor_, start_, end_;
};
} // namespace gUIkits
