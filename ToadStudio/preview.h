#pragma once

#include "project.h"

#include <functional>
#include <memory>

namespace gUIkits { class Box; class RenderCommandList; }

namespace toadstudio {

// Retains the native layout and paint commands between workbench frames.
class DesignSurface {
public:
  DesignSurface();
  ~DesignSurface();
  gUIkits::Box &draw(const Project &project, const std::string &doc,
                     float x, float y, float width, float height, float scale,
                     gUIkits::RenderCommandList &out);

private:
  struct State;
  std::unique_ptr<State> state_;
};

class Preview {
public:
  using Fonts = std::function<void(gUIkits::Box &)>;
  Preview(Project &project, Fonts fonts, bool visible);
  ~Preview();
  std::string open(std::string document);
  std::string pump(double seconds);
  void close();
  gUIkits::Box *box() const;

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace toadstudio
