#pragma once

#include "pipeline.h"

#include <flexUI/element.h>
#include <flexUI/event.h>
#include <flexUI/native_canvas_widget.h>
#include <flexUI/render_command.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace streamflow {

enum class PointerMode { Pan, Select };

enum class DragMode {
  None,
  Pan,
  Marquee,
  DragNode,
  DragFrame,
  ResizeFrame,
  DragShape,
  Wire,
};

struct CanvasController {
  float pan_x = 264.0f;
  float pan_y = 74.0f;
  float scale = 0.78f;
  PointerMode pointer_mode = PointerMode::Pan;
  double anim_time = 0.0;

  // Live interaction state
  DragMode drag_mode = DragMode::None;
  float start_local_x = 0.0f;
  float start_local_y = 0.0f;
  float cur_local_x = 0.0f;
  float cur_local_y = 0.0f;
  float init_pan_x = 0.0f;
  float init_pan_y = 0.0f;
  bool moved = false;

  std::string drag_target_id;
  float init_x = 0.0f;
  float init_y = 0.0f;
  float init_w = 0.0f;
  float init_h = 0.0f;
  std::vector<std::pair<std::string, std::pair<float, float>>> batch_nodes;
  std::vector<std::pair<std::string, std::pair<float, float>>> batch_shapes;

  std::string wire_from_node;
  std::string wire_from_port;
  flexUI::Color wire_color;

  void screen_to_world(float sx, float sy, float &wx, float &wy) const noexcept {
    wx = (sx - pan_x) / scale;
    wy = (sy - pan_y) / scale;
  }

  void world_to_screen(float wx, float wy, float &sx, float &sy) const noexcept {
    sx = pan_x + wx * scale;
    sy = pan_y + wy * scale;
  }

  void zoom_by(float delta, float pivot_x, float pivot_y);
  void fit_view(const PipelineState &state, float view_w, float view_h,
                float left_inset, float right_inset);

  void paint_pipeline(const PipelineState &state, const flexUI::Element &elem,
                      flexUI::RenderCommandList &cmd) const;

  bool handle_input(PipelineState &state, flexUI::NativeCanvasWidget &widget,
                    const flexUI::Event &event, flexUI::Element &elem,
                    const std::function<void()> &on_ui_changed);

  void paint_stream_preview(const PipelineState &state, const FlowNode &node,
                            const flexUI::Element &elem,
                            flexUI::RenderCommandList &cmd) const;
};

} // namespace streamflow
