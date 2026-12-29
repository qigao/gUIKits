/*
 * gUIkits - RenderManager
 *
 * 渲染系统：元素渲染、overlay 渲染
 */

#ifndef GUIKITS_RENDER_MANAGER_H
#define GUIKITS_RENDER_MANAGER_H

#include <gUIkits/export.h>

#include "backdrop.h"
#include "render_command.h"
#include "render_frame.h"
#include <graphics/types.h>

namespace gUIkits {

class GUIKITS_API Element;
class Renderer;

/**
 * RenderManager - 渲染管理器
 *
 * 职责：
 * 1. 渲染元素树
 * 2. 渲染 overlay（dropdown、tooltip 等）
 */
class GUIKITS_API RenderManager {
public:
  explicit RenderManager(Renderer* renderer) : renderer_(renderer) {}

  void set_backdrop_compositor(BackdropCompositor* compositor) {
    if (compositor_ && compositor_ != compositor) compositor_->release_scene();
    compositor_ = compositor;
  }

  // 渲染一帧
  void render_frame(const RenderFrame& frame);

  /**
   * Build the backend-neutral commands for a complete frame without replaying
   * them. Intended for diagnostics, deterministic visual regression tests and
   * offscreen consumers.
   *
   * @complexity Time O(elements + commands), space O(commands).
   */
  RenderCommandList build_frame_commands(
      const RenderFrame& frame,
      const gUIkits::graphics::RendererCapabilities& capabilities);

  // Record only the element tree, without frame, clear or overlay commands.
  RenderCommandList build_tree_commands(const RenderFrame& frame,
      const gUIkits::graphics::RendererCapabilities& capabilities);

  // 渲染整个树
  void render_tree(Element* root);

  // 渲染 overlay 层
  void render_overlays(Element* root);

private:
  class VisualDirtyRecording;
  void render_element(Element* elem, const gUIkits::graphics::Transform& parent_transform,
                      const gUIkits::graphics::RendererCapabilities& capabilities,
                      const gUIkits::graphics::Bounds& viewport, RenderCommandList& commands,
                      VisualDirtyRecording& visual_dirty);
  void render_overlays(Element* root,
                       const gUIkits::graphics::RendererCapabilities& capabilities,
                       RenderCommandList& commands);

  Renderer* renderer_;
  BackdropCompositor* compositor_ = nullptr;
  RenderCommandCache retained_cache_;
};

} // namespace gUIkits

#endif // GUIKITS_RENDER_MANAGER_H
