#pragma once

#include <stun/tree/scene.h>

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

  stun::tree::ArenaAllocator* object_allocator() { return &arena_; }
  stun::tree::Scene* scene() { return &scene_; }

  void render(stun::graphics::Renderer& renderer) { scene_.render(renderer); }

  void animate(stun::tree::Node& node, stun::tree::PropertyID property,
               float start_seconds, float end_seconds, float from, float to,
               PlotEasing easing = PlotEasing::EaseOutCubic);
  void advance(float dt);
  bool has_active_transitions() const noexcept { return !transitions_.empty(); }
  float elapsed_seconds() const noexcept { return time_; }

private:
  struct Transition {
    stun::tree::Node* node;
    stun::tree::PropertyID property;
    float start;
    float end;
    float from;
    float to;
    PlotEasing easing;
  };

  stun::tree::ArenaAllocator arena_{1024 * 1024};
  stun::tree::Scene scene_;
  std::vector<Transition> transitions_;
  float time_ = 0.0f;
};

} // namespace charts::ui
