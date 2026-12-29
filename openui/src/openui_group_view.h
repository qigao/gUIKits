#pragma once

#include <openui/agent_stream.h>
#include <gUIkits/keyed_repeater.h>

namespace openui::detail {

// The public control and the form value stay atomic. Slots in its native
// editor are reused by index and widget type, never by unbounded user keys.
void display_group(gUIkits::UiKeyedRepeater& cells, gUIkits::Element& host, const AgentControl& control, bool enabled,
                   const AgentControl* old);
void reset_group(gUIkits::UiKeyedRepeater& cells, gUIkits::Element& host);
std::optional<OpenUIField> group_edit(const gUIkits::Element& host, const AgentControl& field);
void display_choices(gUIkits::UiKeyedRepeater& cells, gUIkits::Element& host, const AgentControl& control, bool enabled);
std::optional<OpenUIField> choice_edit(const gUIkits::Element& host, const AgentControl& field);
bool date_or_table(const OpenUIGroup& group);
void display_editor(gUIkits::UiKeyedRepeater& cells, gUIkits::Element& host, const AgentControl& control,
                    bool enabled, const AgentControl* old);
std::optional<OpenUIField> editor_edit(const gUIkits::Element& host, const AgentControl& field);
void reset_editor(gUIkits::Element& element);

} // namespace openui::detail
