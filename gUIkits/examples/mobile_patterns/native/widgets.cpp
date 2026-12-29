#include "../drawing.h"

#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/native_canvas_widget.h>
#include <stdexcept>

namespace patterns {
namespace {
class SearchInput final : public InputWidget {
public:
  std::function<void(int)> navigate;
  bool handle_event(const Event &e, Element &el) override {
    if (e.type == EventType::KeyDown && (e.key == KeyCode::Down || e.key == KeyCode::Up)) {
      navigate(e.key == KeyCode::Down ? 1 : -1);
      return true;
    }
    return InputWidget::handle_event(e, el);
  }
};
} // namespace

WidgetRegistry Gallery::widgets() {
  auto registry = gUIkits::components::standard_registry();
  auto registration = registry.register_widget("travel-search", [this](const UiNodeDefinition &) {
    auto field = std::make_unique<SearchInput>();
    field->navigate = [this](int step) {
      if (!matches_.empty()) {
        int n = int(matches_.size());
        match_ = (match_ + n + step) % n;
        refresh(Explore);
      }
    };
    return field;
  });
  if (registration)
    throw std::runtime_error(registration.message);
  auto splash = registry.register_widget("travel-splash", [this](const UiNodeDefinition &) {
    NativeCanvasWidget::Callbacks cb;
    cb.paint = [this](const Element &el, RenderCommandList &out) { paint_splash(el, out); };
    return std::make_unique<NativeCanvasWidget>(std::move(cb));
  });
  if (splash)
    throw std::runtime_error(splash.message);
  auto overlay = registry.register_widget("travel-detail", [this](const UiNodeDefinition &node) {
    NativeCanvasWidget::Callbacks cb;
    cb.paint = [this, id = node.id](const Element &, RenderCommandList &out) {
      paint_detail(id, out);
    };
    if (node.id == "detail") {
      cb.input = [this](NativeCanvasWidget &widget, const Event &e, Element &) {
        if (e.type == EventType::MouseDown)
          widget.request_pointer_capture();
        return detail_input(e);
      };
    }
    return std::make_unique<NativeCanvasWidget>(std::move(cb));
  });
  if (overlay)
    throw std::runtime_error(overlay.message);
  auto error = registry.register_widget("travel-panel", [this](const UiNodeDefinition &node) {
    const auto panel =
        std::find_if(panels.begin(), panels.end(), [&](const auto &p) { return node.id == p.id; });
    if (panel == panels.end())
      throw std::logic_error("Unknown travel panel: " + node.id);
    const Tile tile = Tile(panel - panels.begin());
    NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [this, tile](const Element &, RenderCommandList &out) {
      out.save();
      out.scale(scale_[tile], scale_[tile]);
      paint(tile, out);
      out.restore();
    };
    callbacks.input = [this, tile](NativeCanvasWidget &widget, const Event &e, Element &) {
      bool handled = input(tile, e);
      if (e.type == EventType::MouseDown && drag_ == tile)
        widget.request_pointer_capture();
      return handled;
    };
    return std::make_unique<NativeCanvasWidget>(std::move(callbacks));
  });
  if (error)
    throw std::runtime_error(error.message);
  return registry;
}

void Gallery::paint_splash(const Element &element, RenderCommandList &out) const {
  const float w = element.width(), h = element.height();
  if (w <= 0 || h <= 0)
    return;
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const float p = motion::progress(element);
  const float scale = std::min({1.f, w / 248, h / 240});
  const float cx = w / 2, cy = h / 2;
  out.save();
  out.translate(cx, cy);
  out.scale(scale, scale);

  // Collapse the badge into the departure marker as the plane clears it.
  const float distance = std::min(1.f, p * 2.5f);
  const float depart = distance * (2 - distance);
  const float radius = 48 - 43 * depart;
  d.dot(0, 0, radius, blue);

  // Bank along the tangent of the flight curve. The dots and the plane
  // use the same coordinates even on a landscape surface.
  const float reach = cx / scale + 38;
  const float rise = std::min(cy / scale * .82f, reach * .72f);
  auto altitude = [rise](float u) { return rise * u * (2 - u); };
  const float heading = 45 - 57.29578f * std::atan2(2 * rise * (1 - p), reach);
  const float size = 52 - 18 * depart;
  for (float x = 11; x < p * reach - size * .66f; x += 9)
    if (x > radius + 3)
      d.dot(x, -altitude(x / reach), 1.6f, ui.accent, .78f);
  const float x = p * reach, y = -altitude(p);
  const float bank = heading * std::min(1.f, p * 12);
  // Tint only the part of the aircraft that has cleared the blue badge.
  d.icon(Plane, x, y, size, ui.accent, bank);
  out.clip_rounded_rect(-radius, -radius, 2 * radius, 2 * radius, radius, true);
  d.icon(Plane, x, y, size, white, bank);
  out.restore();
}
} // namespace patterns
