#pragma once

#include "preview.h"

#include <gUIkits/event.h>
#include <gUIkits/render_command.h>

#include <array>
#include <functional>
#include <optional>
#include <unordered_set>

namespace toadstudio {

enum Field {
  TreeSearch,
  PaletteSearch,
  QuickSearch,
  Rename,
  Classes,
  PropertyName,
  PropertyValue,
  BindName,
  BindValue,
  SignalName,
  Receiver,
  Slot,
  WidgetX,
  WidgetY,
  WidgetWidth,
  WidgetHeight,
  InlineText,
  CodePane,
  FieldCount
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  bool inside(float px, float py) const;
  Rect inset(float x_space, float y_space) const;
};

Rect intersect(Rect a, Rect b);

using Color = gUIkits::Color;
constexpr unsigned bg = 0x0b0e10, pane = 0x111416, raised = 0x23272b, border = 0x272b2f;
constexpr unsigned white = 0xf2f4f6, light = 0xd3d7dc, dim = 0x9ba1ab, faint = 0x737b86;
constexpr unsigned cyan = 0x13e6b1, indigo = 0x6852db, mint = 0x30e7ba, amber = 0xf59a56;
Color rgb(unsigned value, float alpha = 1);

struct FieldPlacement {
  Rect area;
  std::string placeholder;
  float font_size = 0;
};

struct Controls {
  std::function<std::string(Field)> read;
  std::function<void(Field, std::string)> write;
  std::function<void(Field)> focus;
  std::function<float(const std::string &, const char *, float, bool)> measure;
  std::function<void()> save;
};

class Workbench {
public:
  Workbench(Project &project, Controls controls);
  void paint(float width, float height, gUIkits::RenderCommandList &out);
  bool event(const gUIkits::Event &event);
  void field_submit(Field field);
  void field_changed(Field field, const std::string &value);
  void synchronize_selection();
  std::string code_text() const;
  const auto &fields() const { return fields_; }
  bool pointer_gesture_active() const { return pressed_ || panning_stage_; }

private:
  using Dock = WorkbenchState::Dock;
  using Code = WorkbenchState::Code;
  using Tab = WorkbenchState::Tab;
  struct Hit {
    Rect area;
    std::string name;
    std::function<void()> run;
    const Json *drag = nullptr;
    std::optional<Selection> widget;
  };
  struct WidgetTarget {
    Rect area;
    Selection selection;
    bool accepts_children = false;
    bool horizontal = false;
    bool page_header = false;
    Rect bounds;
    float scale = 1;
  };
  struct WidgetDrag {
    Selection source;
    bool started = false;
  };
  struct WidgetPlacement {
    WidgetTarget target;
    WidgetDrop drop;
    std::optional<WidgetOffset> offset;
  };
  struct ScrollArea {
    Rect rect;
    float offset = 0;
    float limit = 0;
    float minimum = 0;
  };
  struct FrameOffset {
    float x = 0, y = 0;
  };
  struct FrameDrag {
    Rect titlebar;
    FrameOffset delta;
  };
  struct FrameSize {
    float w, h;
  };
  struct FrameResize {
    std::string document;
    Rect original;
    FrameSize size;
    bool horizontal, vertical;
  };
  enum class LayoutAxis { Row, Column, Grid };
  struct WidgetSizeTarget {
    Selection selection;
    Rect area;
    float scale;
    LayoutAxis parent_axis;
  };
  struct WidgetResize {
    WidgetSizeTarget target;
    std::uint64_t revision;
    std::optional<int> width, height;

    bool fixes_main_axis() const {
      return (target.parent_axis == LayoutAxis::Row && width) ||
             (target.parent_axis == LayoutAxis::Column && height);
    }
  };
  struct ZoomAnchor {
    float x, y, fraction_x, fraction_y;
  };
  struct TreeRow {
    int depth;
    std::string key, label, detail;
    unsigned ink;
    Selection selection;
    bool expandable = false;
  };
  struct Style {
    std::array<float, 4> padding{};
    float width = 0, height = 0, font = 12, radius = 0, gap = 0;
    int grow = 0, cols = 0, span = 1;
    bool row = false, bold = false, hidden = false, w_full = false, h_full = false;
    bool stretch = true, justify_end = false, justify_center = false, justify_between = false;
    Color fill{}, text{}, stroke{};
    float stroke_width = 0;
  };

  Project &project_;
  WorkbenchState &s_;
  Controls controls_;
  gUIkits::RenderCommandList *out_ = nullptr;
  Rect window_, clip_, center_, shell_area_, frame_titlebar_, stage_selection_, tray_;
  Rect frame_right_grip_, frame_bottom_grip_, frame_corner_grip_, widget_size_grip_;
  ScrollArea outline_, inspector_, gallery_, stage_scroll_;
  float stage_scroll_x_ = 0, stage_scroll_limit_x_ = 0, stage_scroll_min_x_ = 0;
  std::string stage_frame_doc_;
  std::map<std::string, FrameOffset, std::less<>> frame_offsets_;
  std::map<std::string, FrameSize, std::less<>> frame_sizes_;
  std::optional<FrameDrag> frame_drag_;
  std::optional<FrameResize> frame_resize_;
  std::optional<WidgetSizeTarget> widget_size_target_;
  std::optional<WidgetResize> widget_resize_;
  std::optional<ZoomAnchor> zoom_anchor_;
  std::array<FieldPlacement, FieldCount> fields_{};
  std::unordered_set<std::string> collapsed_;
  std::vector<Hit> hits_;
  std::vector<WidgetTarget> stage_targets_, drop_targets_;
  const Json *drag_item_ = nullptr;
  const Json *mouse_item_ = nullptr;
  std::optional<WidgetDrag> widget_drag_;
  std::string pressed_name_, focus_, last_stage_;
  float mouse_x_ = -1, mouse_y_ = -1, press_x_ = -1, press_y_ = -1;
  bool pressed_ = false, panning_stage_ = false;
  Clock::time_point last_click_{};
  Selection inline_{{}, {}};
  std::string inline_key_;
  float canvas_zoom_ = 1;

  static constexpr int min_zoom = 25, max_zoom = 200, zoom_step = 10;
  static constexpr float canvas_margin_x = 23.5f, canvas_margin_top = 24, canvas_margin_y = 52;

  void shape(Rect r, Color fill, float radius = 0, Color line = rgb(0, 0), float stroke = 0);
  void line(float x1, float y1, float x2, float y2, Color ink, float width = 1);
  void circle(float x, float y, float r, unsigned ink);
  void icon(std::string_view name, Rect box, unsigned ink);
  float ui_font_size(float size) const;
  float width(std::string_view text, float size, bool bold, bool mono) const;
  void text(std::string_view tn, Rect r, float font = 14, unsigned ink = white, bool bold = false,
            bool centered = false, bool mono = false);
  void label(std::string_view tn, Rect r, float font = 13, unsigned ink = dim);
  void hit(Rect r, std::string name, std::function<void()> run, const Json *drag = nullptr,
           std::optional<Selection> widget = {});
  void button(Rect r, std::string label, std::function<void()> run, unsigned fill = raised,
              unsigned ink = light, unsigned edge = border, float font = 13, std::string name = {},
              std::string_view glyph = {});
  void clip(Rect r, const std::function<void()> &draw);
  void scrollbar(const ScrollArea &area);
  void field(Field id, Rect r, std::string placeholder, bool box = true, float font_size = 0);
  void choose(std::string doc, std::string id = {});
  void choose_tab(Tab tab);
  void toggle_palette();
  void live();
  void quick_insert();
  void apply_item(const Json &item, Selection target);
  void edit_inline(Selection selection);
  std::vector<const Json *> palette_matches(const std::string &query) const;
  void header(Rect r);
  void navigation(Rect r);
  void outline(Rect r);
  void tree_rows(std::vector<TreeRow> &rows, const std::string &doc, Xml node, int depth,
                 std::string path);
  void sidebar(Rect r);
  void property_inspector(Rect r);
  void signal_inspector(Rect r);
  void style_inspector(Rect r);
  void palette(Rect r);
  void quick_dialog();
  void font_settings();
  void close_font_settings();
  void code(Rect r);
  void status(Rect r);
  void stage(Rect r);
  void zoom_stage(int level, float x, float y);
  void reset_stage_zoom(int level);
  void fit_stage();
  void pan_stage(float dx, float dy);
  void drag_frame(float x, float y);
  void finish_frame_drag(float x, float y);
  void update_resize(float x, float y);
  void finish_resize(float x, float y);
  void stage_zoom_controls(Rect r);
  void draw_tray(Rect r);
  Style style(Xml node, float factor, bool hover) const;
  Color class_color(std::string_view key, Color fallback) const;
  float desired(Xml node, float factor, bool horizontal) const;
  DesignSurface surface_;
  void render_surface(const std::string &doc, Rect box, float factor);
  Rect register_target(Xml node, const std::string &doc, Rect box, float factor, LayoutAxis parent_axis);
  void backdrop(Xml node, const std::string &doc, Rect box, float factor);
  void render_node(Xml node, const std::string &doc, Rect box, float factor,
                   LayoutAxis parent_axis = LayoutAxis::Column);
  std::optional<WidgetPlacement> widget_placement(float x, float y) const;
  void draw_widget_drag();
  void draw_widget(Xml node, const std::string &doc, Rect r, const Style &style, float factor);
  void draw_table(Xml node, Rect r, float factor);
  void draw_selection();
  std::string evaluated(Xml node, std::string_view property_name) const;
};

} // namespace toadstudio
