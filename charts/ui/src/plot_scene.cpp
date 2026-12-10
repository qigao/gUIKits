#include <charts/ui/plot_scene.h>

#include <algorithm>

namespace charts::ui {

void PlotScene::animate(stun::tree::Node& node, stun::tree::PropertyID property,
                        float start_seconds, float end_seconds, float from, float to) {
  transitions_.push_back({&node, property, time_ + start_seconds,
                          time_ + end_seconds, from, to});
}

void PlotScene::advance(float dt) {
  time_ += dt;
  for (const auto& transition : transitions_) {
    const float progress = time_ >= transition.end ? 1.0f :
        std::clamp((time_ - transition.start) / (transition.end - transition.start), 0.0f, 1.0f);
    transition.node->set_animated_property(transition.property,
        transition.from + (transition.to - transition.from) * progress);
  }
  transitions_.erase(std::remove_if(transitions_.begin(), transitions_.end(),
      [this](const Transition& transition) { return time_ >= transition.end; }), transitions_.end());
}

} // namespace charts::ui
