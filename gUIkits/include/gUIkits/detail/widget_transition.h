#pragma once

#include <gUIkits/export.h>

#include <gUIkits/motion/timeline.h>

namespace gUIkits {
class GUIKITS_API Element;
class GUIKITS_API RenderCommandList;

namespace detail {

// For custom-painted parts that don't have an independent style node per item.
// The host owns invalidation, so virtual controls can damage just one row.
class GUIKITS_API WidgetTransition {
public:
  void start(const Element* host, float from = 0, float to = 1, const Element* part = nullptr);
  void finish() { active_ = false; value_ = to_; }
  bool advance(const Element& host);
  bool active() const { return active_; }
  float value() const { return value_; }

private:
  motion::Transition timing_;
  float from_ = 0, to_ = 1, value_ = 1;
  bool active_ = false;
};

// Overlay coordinates and input stay in screen space during a fade.
class GUIKITS_API OverlayFade {
public:
  OverlayFade(RenderCommandList&, const WidgetTransition&);
  ~OverlayFade();
  OverlayFade(const OverlayFade&) = delete;
  OverlayFade& operator=(const OverlayFade&) = delete;
private:
  RenderCommandList* commands_ = nullptr;
};

} // namespace detail
} // namespace gUIkits
