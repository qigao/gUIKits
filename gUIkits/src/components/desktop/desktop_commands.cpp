#include <gUIkits/components/desktop_commands.h>
#include <algorithm>
#include <utility>

namespace gUIkits {
namespace {
constexpr int modifiers = int(KeyMod::Shift) | int(KeyMod::Control) |
                          int(KeyMod::Alt) | int(KeyMod::Super);
}

bool DesktopCommands::define(std::string id, Command command) {
  if (id.empty() || !command.action || commands_.count(id)) return false;
  const auto& key = command.shortcut;
  if (key.modifiers & ~modifiers) return false;
  if (key.key != KeyCode::Unknown) {
    for (const auto& entry : commands_) {
      const auto& bound = entry.second.shortcut;
      if (bound.key == key.key && bound.modifiers == key.modifiers) return false;
    }
  }
  commands_.emplace(id, std::move(command));
  notify(std::move(id), true);
  return true;
}

const DesktopCommands::Command* DesktopCommands::find(const std::string& id) const {
  auto it = commands_.find(id);
  return it == commands_.end() ? nullptr : &it->second;
}

bool DesktopCommands::set_enabled(const std::string& id, bool enabled) {
  auto it = commands_.find(id);
  if (it == commands_.end() || it->second.enabled == enabled) return false;
  it->second.enabled = enabled;
  notify(id);
  return true;
}

bool DesktopCommands::set_checked(const std::string& id, bool checked) {
  auto it = commands_.find(id);
  if (it == commands_.end() || it->second.checked == checked) return false;
  it->second.checked = checked;
  notify(id);
  return true;
}

bool DesktopCommands::set_label(const std::string& id, std::string label) {
  auto it = commands_.find(id);
  if (it == commands_.end() || it->second.label == label) return false;
  it->second.label = std::move(label);
  notify(it->first, true);
  return true;
}

bool DesktopCommands::invoke(const std::string& id) const {
  const auto* command = find(id);
  if (!command || !command->enabled) return false;
  auto action = command->action;
  action();
  return true;
}

bool DesktopCommands::dispatch_shortcut(Event& event, const DesktopCommands* active_view) const {
  if (event.type != EventType::KeyDown || event.key == KeyCode::Unknown ||
      event.handled || !event.propagate || event.composition_observed ||
      !event.composition_text.empty()) return false;
  if (active_view && active_view != this && active_view->dispatch_shortcut(event)) return true;
  for (const auto& entry : commands_) {
    const auto& shortcut = entry.second.shortcut;
    if (shortcut.key != event.key || shortcut.modifiers != (event.mods & modifiers)) continue;
    event.handled = true;
    // A view may override a window ID without repeating its key binding.
    const auto* scope = active_view && active_view->find(entry.first) ? active_view : this;
    if (!event.repeat) scope->invoke(entry.first);
    return true;
  }
  return false;
}

DesktopCommands::Subscription DesktopCommands::observe(Observer callback) {
  observers_.erase(std::remove_if(observers_.begin(), observers_.end(),
      [](const auto& weak) { return weak.expired(); }), observers_.end());
  auto token = std::make_shared<const Observer>(std::move(callback));
  observers_.push_back(token);
  return token;
}

void DesktopCommands::notify(std::string id, bool label_changed) {
  const auto snapshot = observers_;
  for (const auto& weak : snapshot) {
    if (auto observer = weak.lock()) (*observer)(id, label_changed);
  }
}

} // namespace gUIkits
