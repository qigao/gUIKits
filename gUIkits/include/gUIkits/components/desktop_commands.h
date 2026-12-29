#pragma once

#include <gUIkits/export.h>

#include <gUIkits/event.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gUIkits {

// UI-thread command table. Keep one instance per window or active view.
class GUIKITS_API DesktopCommands final {
public:
  struct Shortcut {
    KeyCode key = KeyCode::Unknown;
    int modifiers = 0;
    std::string display;
  };
  struct Command {
    std::string label;
    std::function<void()> action;
    bool enabled = true;
    bool checked = false;
    Shortcut shortcut{};
  };

  DesktopCommands() = default;
  DesktopCommands(const DesktopCommands&) = delete;
  DesktopCommands& operator=(const DesktopCommands&) = delete;

  // Reject duplicate IDs and ambiguous accelerators within one scope.
  bool define(std::string id, Command command);
  const Command* find(const std::string& id) const;
  bool set_enabled(const std::string& id, bool enabled);
  bool set_checked(const std::string& id, bool checked);
  bool set_label(const std::string& id, std::string label);
  bool invoke(const std::string& id) const;

  // Call after focused input, when allowed by the host's modal and IME policy.
  // Disabled matches and key repeats consume the shortcut without invoking it.
  bool dispatch_shortcut(Event& event, const DesktopCommands* active_view = nullptr) const;

  using Observer = std::function<void(const std::string& id, bool label_changed)>;
  // Destroy the returned subscription to disconnect.
  using Subscription = std::shared_ptr<const Observer>;
  Subscription observe(Observer callback);

private:
  void notify(std::string id, bool label_changed = false);
  std::unordered_map<std::string, Command> commands_;
  std::vector<std::weak_ptr<const Observer>> observers_;
};

} // namespace gUIkits
