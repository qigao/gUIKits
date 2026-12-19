#pragma once

#include <gUIkits/tree/scene.h>

#include <memory>
#include <vector>

namespace charts::ui {

enum class PlotEasing {
  Linear,
  EaseOutCubic,
  EaseInOutCubic,
  EaseOutBack,
};

// Owns the arena and the short scalar transitions used by chart marks.
class PlotScene {
public:
  static std::shared_ptr<PlotScene> create(float width, float height) {
    return std::make_shared<PlotScene>(width, height);
  }

  static float evaluate_easing(PlotEasing easing, float t) noexcept;

  PlotScene(float width, float height) : scene_(width, height, arena_) {}

  gUIkits::tree::ArenaAllocator* object_allocator() { return &arena_; }
  gUIkits::tree::Scene* scene() { return &scene_; }

  void render(gUIkits::graphics::Renderer& renderer) { scene_.render(renderer); }

  void animate(gUIkits::tree::Node& node, gUIkits::tree::PropertyID property,
               float start_seconds, float end_seconds, float from, float to,
               PlotEasing easing = PlotEasing::EaseOutCubic);
  void advance(float dt);
  bool has_active_transitions() const noexcept { return !transitions_.empty(); }
  float elapsed_seconds() const noexcept { return time_; }

private:
  struct Transition {
    gUIkits::tree::Node* node;
    gUIkits::tree::PropertyID property;
    float start;
    float end;
    float from;
    float to;
    PlotEasing easing;
  };

  gUIkits::tree::ArenaAllocator arena_{1024 * 1024};
  gUIkits::tree::Scene scene_;
  std::vector<Transition> transitions_;
  float time_ = 0.0f;
};

} // namespace charts::ui
