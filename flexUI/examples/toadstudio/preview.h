#pragma once

#include "project.h"

#include <functional>
#include <memory>

namespace flexUI { class Box; }

namespace toadstudio {

class Preview {
public:
  using Fonts = std::function<void(flexUI::Box &)>;
  Preview(Project &project, Fonts fonts, bool visible);
  ~Preview();
  std::string open(std::string document);
  std::string pump(double seconds);
  void close();
  flexUI::Box *box() const;

private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace toadstudio
