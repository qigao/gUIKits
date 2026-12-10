#pragma once

#include <stun/tree/scene.h>

#include <memory>
#include <vector>

namespace charts::ui {

// Owns the arena and the short scalar transitions used by chart marks.
class PlotScene {
public:
  static std::shared_ptr<PlotScene> create(float width, float height) {
    return std::make_shared<PlotScene>(width, height);
  }

  PlotScene(float width, float height) : scene_(width, height, arena_) {}

  stun::tree::ArenaAllocator* object_allocator() { return &arena_; }
  stun::tree::Scene* scene() { return &scene_; }

  void render(stun::graphics::Renderer& renderer) { scene_.render(renderer); }

  void animate(stun::tree::Node& node, stun::tree::PropertyID property,
               float start_seconds, float end_seconds, float from, float to);
  void advance(float dt);

private:
  struct Transition {
    stun::tree::Node* node;
    stun::tree::PropertyID property;
    float start;
    float end;
    float from;
    float to;
  };

  stun::tree::ArenaAllocator arena_{1024 * 1024};
  stun::tree::Scene scene_;
  std::vector<Transition> transitions_;
  float time_ = 0.0f;
};

} // namespace charts::ui
