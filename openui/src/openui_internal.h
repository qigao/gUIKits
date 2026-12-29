#pragma once

#include <openui/agent_stream.h>

namespace openui::detail {

inline constexpr size_t max_openui_message = 192 * 1024;
std::optional<std::string> checked_openui_message(const OpenUIMessage& message);
std::string_view agent_language(const std::string& info);
inline bool is_diagram_type(std::string_view type) {
  return type == "mermaid" || type == "dot" || type == "infographic";
}

// Keep the JSON protocol's validators and resource limits as the single
// admission path for the normalized component tree.
size_t admit_openui(AgentSnapshot& model, const std::string& tree);
AgentBlock openui_block(AgentSnapshot& model, const gUIkits::MarkdownWidget::Fence& fence,
                        OpenUILibrary library, const NativeComponents& components,
                        std::shared_ptr<OpenUIFence>& cursor, const AgentSnapshot* previous);
bool openui_function_name(std::string_view name, OpenUILibrary library);
bool openui_identifier(std::string_view name);
void report_openui(AgentSnapshot& model, OpenUIDiagnostic issue);
std::string program_prompt(bool edit, bool url_events, OpenUILibrary library,
                           const NativeComponents& components = {}, AgentProtocol protocol = AgentProtocol::OpenUI);
struct OpenUIArgument {
  std::string json;
  bool literal;
};
std::string invoke_openui_function(const OpenUIFunction& function,
                                   const std::vector<OpenUIArgument>& args, AgentSnapshot& model);
std::optional<gUIkits::JsonValue::Object> bind_openui_action(const OpenUIActionDefinition& action,
    const std::vector<OpenUIArgument>& args, AgentSnapshot& model);
bool valid_openui_event(const OpenUIEffect& effect);
bool react_form_ready(const AgentSnapshot& model, const AgentControl& button);
} // namespace openui::detail
