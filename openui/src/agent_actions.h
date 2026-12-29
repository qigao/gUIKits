#pragma once

#include <openui/agent_preview.h>
#include "openui_internal.h"
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>
#include <core/vstr.h>
#include <json_parser.h>

#include <algorithm>
#include <atomic>
#include <unordered_map>
#include <utility>

namespace openui::detail {

// Element click callbacks also support direct application invocation. Admit
// only gestures routed through the native dispatcher for this enabled button.
class ActionButton final : public gUIkits::ButtonWidget {
public:
  bool handle_event(const gUIkits::Event& event, gUIkits::Element& host) override {
    using namespace gUIkits;
    if (event.type == EventType::MouseDown)
      armed_ = !is_disabled() && event.button == MouseButton::Left;
    if (event.type == EventType::KeyDown)
      armed_ = !is_disabled() && !event.repeat &&
               (event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter ||
                event.key == KeyCode::Space);
    if (event.type == EventType::MouseUp || event.type == EventType::FocusOut)
      armed_ = false;
    return ButtonWidget::handle_event(event, host);
  }

  bool consume(gUIkits::Box& box, gUIkits::Element& host) {
    if (!armed_ || is_disabled() || is_loading() || !host.is_effectively_visible() ||
        host.has_state("disabled")) return false;
    const auto state = box.inspect_subtree_borrowers(&host);
    if (!state || !state.native_event_dispatching) return false;
    armed_ = false;
    return true;
  }

  void enable(bool enabled) {
    armed_ = false;
    set_disabled(!enabled);
    if (auto* host = host_element()) host->focusable = enabled;
  }

private:
  bool armed_ = false;
};

// Per mounted message. The widget callback holds a weak grant, so copies
// cannot act on a recycled element, a reauthorized ID or a destroyed preview.
class ActionBindings {
  using Element = gUIkits::Element;
  struct Grant {
    AgentPermission permission;
    gUIkits::Box* box;
    Element* button;
    std::vector<Element*> fields;
  };
  std::unordered_map<std::string, std::shared_ptr<Grant>> grants_;
  std::optional<AgentEvent> pending_;
  float next_time_ = 0;
  std::uint64_t revision_ = 0;

  static bool valid_text(const std::string& value) {
    if (value.size() > 4096 || value.find('\0') != value.npos) return false;
    const auto bytes = vstr_from_buf(value.data(), value.size());
    return vstr_utf8_valid(bytes) && vstr_utf8_len(bytes) <= 1024;
  }

  static std::optional<std::string> encode(const AgentEvent& event) {
    using Json = std::unique_ptr<json_value_t, decltype(&json_free)>;
    Json root(json_create_object(), json_free);
    Json fields(json_create_object(), json_free);
    // Keep 64-bit identifiers exact even in consumers using JS numbers.
    if (!root || !fields ||
        !json_object_set_number(root.get(), "v", 2) ||
        !json_object_set_string(root.get(), "kind", event.kind == AgentEvent::Kind::Click ? "click" : "submit") ||
        !json_object_set_string(root.get(), "generation", std::to_string(event.generation).c_str()) ||
        !json_object_set_string(root.get(), "revision", std::to_string(event.revision).c_str()) ||
        !json_object_set_string(root.get(), "sequence", std::to_string(event.sequence).c_str()) ||
        !json_object_set_string(root.get(), "control_id", event.control_id.c_str()) ||
        !json_object_set_string(root.get(), "action", event.action.c_str())) return std::nullopt;
    for (const auto& field : event.fields) {
      if (const auto* value = std::get_if<std::string>(&field.value)) {
        if (!json_object_set_string(fields.get(), field.id.c_str(), value->c_str())) return std::nullopt;
      } else if (!json_object_set_bool(fields.get(), field.id.c_str(), std::get<bool>(field.value))) {
        return std::nullopt;
      }
    }
    if (!json_object_add_checked(root.get(), "fields", fields.get())) return std::nullopt;
    fields.release();
    size_t length = 0;
    std::unique_ptr<char, decltype(&json_serialize_free)> bytes(
        json_serialize(root.get(), &length), json_serialize_free);
    if (!bytes) return std::nullopt;
    return std::string(bytes.get(), length);
  }

  void activate(const Grant& grant) {
    auto& box = *grant.box;
    auto& button = *grant.button;
    if (!button.widget_as<ActionButton>()->consume(box, button) ||
        pending_ || box.time() < next_time_) return;
    const auto& permit = grant.permission;
    AgentEvent result{grant.fields.empty() ? AgentEvent::Kind::Click : AgentEvent::Kind::Submit,
                      permit.generation, revision_, 0, permit.control_id, permit.action, {}};
    for (size_t i = 0; i < grant.fields.size(); ++i) {
      auto* element = grant.fields[i];
      if (!element->is_effectively_visible() || element->has_state("disabled")) return;
      const auto& id = permit.fields[i];
      if (auto* input = element->widget_as<gUIkits::InputWidget>()) {
        const auto& value = input->text();
        if (input->is_password() || input->is_disabled() || !valid_text(value)) return;
        result.fields.push_back({id, value});
      } else if (auto* select = element->widget_as<gUIkits::SelectWidget>()) {
        const auto value = select->selected_value();
        if (select->is_disabled() || !valid_text(value)) return;
        result.fields.push_back({id, value});
      } else if (auto* checkbox = element->widget_as<gUIkits::CheckboxWidget>()) {
        if (checkbox->is_disabled()) return;
        result.fields.push_back({id, checkbox->is_checked()});
      } else return;
    }
    static std::atomic<std::uint64_t> sequence{1};
    result.sequence = sequence.fetch_add(1, std::memory_order_relaxed);
    pending_ = std::move(result);
    next_time_ = box.time() + 250.f;
  }

public:
  ~ActionBindings() { clear(); }

  void published(const AgentSnapshot& model) {
    revision_ = model.revision();
    if (model.cancelled()) clear();
  }

  bool authorize(gUIkits::Box& box, const AgentSnapshot& model,
                 const std::vector<Element*>& bound, const AgentPermission& permit) {
    if (model.openui() && (!model.closed() || model.pending_effect || !model.diagnostics.empty())) return false;
    if (permit.generation != model.generation() || model.cancelled() ||
        permit.control_id.empty() || permit.action.empty() || permit.action.size() > 128 ||
        !valid_text(permit.action) || permit.fields.size() > 16) return false;
    const auto& controls = model.controls;
    size_t index = 0;
    while (index < controls.size() && controls[index]->id != permit.control_id) ++index;
    if (index == controls.size()) return false;
    const auto& control = *controls[index];
    if (model.openui() && !react_form_ready(model, control)) return false;
    if (control.kind == AgentKind::Form) {
      if (permit.fields.empty()) return false;
    } else if (control.kind != AgentKind::Button || !permit.fields.empty()) return false;
    auto grant = std::make_shared<Grant>();
    grant->box = &box;
    grant->button = bound.at(index);
    grant->permission = permit;
    for (const auto& field : permit.fields) {
      auto match = std::find_if(control.children.begin(), control.children.end(),
                                [&](size_t child) { return controls[child]->id == field; });
      if (match == control.children.end()) return false;
      auto* element = bound.at(*match);
      if (std::find(grant->fields.begin(), grant->fields.end(), element) != grant->fields.end())
        return false;
      grant->fields.push_back(element);
    }
    revoke(permit.control_id);
    grants_.emplace(permit.control_id, grant);
    grant->button->on_click([this, weak = std::weak_ptr<Grant>(grant)] {
      if (auto active = weak.lock()) activate(*active);
    });
    grant->button->widget_as<ActionButton>()->enable(true);
    return true;
  }

  void revoke(const std::string& id) {
    const auto it = grants_.find(id);
    if (it == grants_.end()) return;
    auto* button = it->second->button;
    button->on_click({});
    button->widget_as<ActionButton>()->enable(false);
    if (pending_ && pending_->control_id == id) pending_.reset();
    grants_.erase(it);
  }

  void clear(bool reset_cooldown = true) {
    while (!grants_.empty()) revoke(grants_.begin()->first);
    pending_.reset();
    if (reset_cooldown) next_time_ = 0;
  }

  const AgentEvent* pending() const { return pending_ ? &*pending_ : nullptr; }

  std::optional<std::string> confirm(std::uint64_t sequence) {
    if (!pending_ || pending_->sequence != sequence) return std::nullopt;
    auto bytes = encode(*pending_);
    if (bytes) pending_.reset();
    return bytes;
  }

  bool reject(std::uint64_t sequence) {
    if (!pending_ || pending_->sequence != sequence) return false;
    pending_.reset();
    return true;
  }

  std::optional<AgentEvent> take() { return std::exchange(pending_, std::nullopt); }
};

} // namespace openui::detail
