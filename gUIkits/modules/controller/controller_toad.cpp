#include "gUIkits/controller_toad.h"

#include <toad/script.h>

// The actual production compiler rejects incompatible Toad headers.
static_assert(TOAD_SCRIPT_HOST_ABI_VERSION == 1u,
              "gUIkits requires Toad host ABI v1");

#include <array>
#include <cmath>
#include <exception>
#include <initializer_list>
#include <limits>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gUIkits {
namespace {

toad_script_string_view_t string_view(std::string_view value) noexcept {
  return {value.data(), value.size()};
}

toad_script_value_view_t integer_value(std::int64_t value) noexcept {
  toad_script_value_view_t result{};
  result.kind = TOAD_SCRIPT_VALUE_INT64;
  result.as.integer = value;
  return result;
}

toad_script_value_view_t number_value(double value) noexcept {
  toad_script_value_view_t result{};
  result.kind = TOAD_SCRIPT_VALUE_NUMBER;
  result.as.number = value;
  return result;
}

toad_script_value_view_t bool_value(bool value) noexcept {
  toad_script_value_view_t result{};
  result.kind = TOAD_SCRIPT_VALUE_BOOL;
  result.as.boolean = value ? 1 : 0;
  return result;
}

toad_script_value_view_t text_value(std::string_view value) noexcept {
  toad_script_value_view_t result{};
  result.kind = TOAD_SCRIPT_VALUE_STRING;
  result.as.string = string_view(value);
  return result;
}

toad_script_record_entry_view_t record_entry(std::string_view key,
                                              toad_script_value_view_t value) noexcept {
  return {string_view(key), value};
}

template <typename T> void override_if_nonzero(T &target, T requested) noexcept {
  if (requested != 0) {
    target = requested;
  }
}

const char *event_kind_name(UiEventKind event) noexcept {
  switch (event) {
  case UiEventKind::Click:
    return "click";
  case UiEventKind::MouseMove:
    return "mouse_move";
  case UiEventKind::MouseDown:
    return "mouse_down";
  case UiEventKind::MouseUp:
    return "mouse_up";
  case UiEventKind::MouseWheel:
    return "mouse_wheel";
  case UiEventKind::KeyDown:
    return "key_down";
  case UiEventKind::KeyUp:
    return "key_up";
  case UiEventKind::TextInput:
    return "text_input";
  case UiEventKind::KeyInputComplete:
    return "key_input_complete";
  case UiEventKind::FocusIn:
    return "focus_in";
  case UiEventKind::FocusOut:
    return "focus_out";
  case UiEventKind::CompositionStart:
    return "composition_start";
  case UiEventKind::CompositionUpdate:
    return "composition_update";
  case UiEventKind::CompositionEnd:
    return "composition_end";
  case UiEventKind::Change:
    return "change";
  case UiEventKind::Submit:
    return "submit";
  case UiEventKind::AnimationEnd:
    return "animation_end";
  case UiEventKind::AnimationCancel:
    return "animation_cancel";
  }
  return nullptr;
}

const char *composition_attribute_name(CompositionAttribute attribute) noexcept {
  switch (attribute) {
  case CompositionAttribute::Unknown: return "unknown";
  case CompositionAttribute::Input: return "input";
  case CompositionAttribute::Converted: return "converted";
  case CompositionAttribute::TargetConverted: return "target_converted";
  case CompositionAttribute::TargetInput: return "target_input";
  case CompositionAttribute::InputError: return "input_error";
  case CompositionAttribute::FixedConverted: return "fixed_converted";
  case CompositionAttribute::Selected: return "selected";
  case CompositionAttribute::Emphasized: return "emphasized";
  }
  return nullptr;
}

const char *completion_status_name(ApplicationCompletionStatus status) noexcept {
  switch (status) {
  case ApplicationCompletionStatus::Succeeded:
    return "succeeded";
  case ApplicationCompletionStatus::Failed:
    return "failed";
  case ApplicationCompletionStatus::Cancelled:
    return "cancelled";
  }
  return nullptr;
}

ScriptModuleErrorCode map_status(toad_script_status_t status) noexcept {
  switch (status) {
  case TOAD_SCRIPT_STATUS_OK:
    return ScriptModuleErrorCode::None;
  case TOAD_SCRIPT_STATUS_PARSE_ERROR:
  case TOAD_SCRIPT_STATUS_VALIDATION_ERROR:
    return ScriptModuleErrorCode::CompileFailure;
  case TOAD_SCRIPT_STATUS_NOT_FOUND:
  case TOAD_SCRIPT_STATUS_INVALID_EXPORT_HANDLE:
    return ScriptModuleErrorCode::InvalidExport;
  case TOAD_SCRIPT_STATUS_LIMIT_EXCEEDED:
  case TOAD_SCRIPT_STATUS_OUT_OF_MEMORY:
    return ScriptModuleErrorCode::ResourceLimitExceeded;
  case TOAD_SCRIPT_STATUS_INTERRUPTED:
    return ScriptModuleErrorCode::Interrupted;
  default:
    return ScriptModuleErrorCode::RuntimeFailure;
  }
}

std::string copy_error_message(toad_script_result_t *result, toad_script_status_t status,
                               std::string_view operation) {
  toad_script_error_info_t info{};
  info.struct_size = sizeof(info);
  if (result != nullptr && toad_script_result_get_error(result, &info) == TOAD_SCRIPT_STATUS_OK &&
      info.message.data != nullptr) {
    return std::string(info.message.data, info.message.size);
  }
  return std::string(operation) + " failed with Toad status " + std::to_string(status);
}

ScriptModuleError make_error(toad_script_result_t *result, toad_script_status_t status,
                             std::string_view operation) {
  return {map_status(status), copy_error_message(result, status, operation)};
}

ScriptModuleError invalid_effect(std::string message) {
  return {ScriptModuleErrorCode::RuntimeFailure, std::move(message)};
}

ScriptModuleError validate_fields(const toad_script_value_view_t &record,
                                  std::initializer_list<std::string_view> allowed,
                                  std::string_view subject) {
  for (std::size_t index = 0; index < record.as.record.count; ++index) {
    const auto &key = record.as.record.entries[index].key;
    if (key.data == nullptr && key.size != 0) {
      return invalid_effect("Toad " + std::string(subject) + " has an invalid field name");
    }
    const std::string_view name =
        key.size == 0 ? std::string_view{} : std::string_view(key.data, key.size);
    bool known = false;
    for (const auto candidate : allowed) {
      if (name == candidate) {
        known = true;
        break;
      }
    }
    if (!known) {
      return invalid_effect("unknown Toad " + std::string(subject) + " field '" +
                            std::string(name) + "'");
    }
  }
  return {};
}

const toad_script_value_view_t *find_field(const toad_script_value_view_t &record,
                                            std::string_view name) noexcept {
  if (record.kind != TOAD_SCRIPT_VALUE_RECORD) {
    return nullptr;
  }
  for (std::size_t index = 0; index < record.as.record.count; ++index) {
    const auto &entry = record.as.record.entries[index];
    if (entry.key.size == name.size() && entry.key.data != nullptr &&
        std::string_view(entry.key.data, entry.key.size) == name) {
      return &entry.value;
    }
  }
  return nullptr;
}

bool required_string(const toad_script_value_view_t &record, std::string_view field,
                     std::string &output, ScriptModuleError &error) {
  const auto *value = find_field(record, field);
  if (value == nullptr || value->kind != TOAD_SCRIPT_VALUE_STRING) {
    error =
        invalid_effect("Toad effect field '" + std::string(field) + "' must be a string");
    return false;
  }
  if (value->as.string.size == 0) {
    output.clear();
    return true;
  }
  if (value->as.string.data == nullptr) {
    error = invalid_effect("Toad effect field '" + std::string(field) +
                           "' contains an invalid string view");
    return false;
  }
  output.assign(value->as.string.data, value->as.string.size);
  return true;
}

bool required_bool(const toad_script_value_view_t &record, std::string_view field, bool &output,
                   ScriptModuleError &error) {
  const auto *value = find_field(record, field);
  if (value == nullptr || value->kind != TOAD_SCRIPT_VALUE_BOOL) {
    error =
        invalid_effect("Toad effect field '" + std::string(field) + "' must be a boolean");
    return false;
  }
  output = value->as.boolean != 0;
  return true;
}

bool required_number(const toad_script_value_view_t &record, std::string_view field,
                     double &output, ScriptModuleError &error) {
  const auto *value = find_field(record, field);
  if (value == nullptr ||
      (value->kind != TOAD_SCRIPT_VALUE_NUMBER && value->kind != TOAD_SCRIPT_VALUE_INT64)) {
    error =
        invalid_effect("Toad effect field '" + std::string(field) + "' must be a number");
    return false;
  }
  output = value->kind == TOAD_SCRIPT_VALUE_NUMBER ? value->as.number
                                                    : static_cast<double>(value->as.integer);
  if (!std::isfinite(output)) {
    error = invalid_effect("Toad effect field '" + std::string(field) + "' must be finite");
    return false;
  }
  return true;
}

bool required_positive_integer(const toad_script_value_view_t &record, std::string_view field,
                               std::uint64_t &output, ScriptModuleError &error) {
  const auto *value = find_field(record, field);
  if (value == nullptr || value->kind != TOAD_SCRIPT_VALUE_INT64 || value->as.integer <= 0) {
    error = invalid_effect("Toad effect field '" + std::string(field) +
                           "' must be a positive int64");
    return false;
  }
  output = static_cast<std::uint64_t>(value->as.integer);
  return true;
}

bool required_target(const toad_script_value_view_t &record, UiHandle &target,
                     ScriptModuleError &error) {
  const auto *value = find_field(record, "target");
  if (value == nullptr || value->kind != TOAD_SCRIPT_VALUE_RECORD) {
    error = invalid_effect("Toad mutation field 'target' must be a record");
    return false;
  }
  if (!required_string(*value, "id", target.id, error) ||
      !required_positive_integer(*value, "generation", target.generation, error)) {
    return false;
  }
  if (!target) {
    error = invalid_effect("Toad mutation target must be valid");
    return false;
  }
  return true;
}

ScriptModuleError append_mutation(const toad_script_value_view_t &encoded,
                                  UiMutationBatch &batch) {
  if (encoded.kind != TOAD_SCRIPT_VALUE_RECORD) {
    return invalid_effect("Toad mutation entry must be a record");
  }
  std::string type;
  ScriptModuleError error;
  if (!required_string(encoded, "type", type, error)) {
    return error;
  }

  UiMutation mutation;
  if (type == "set_text") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "text"}, "set_text mutation");
        field_error) {
      return field_error;
    }
    SetTextMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "text", value.text, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_attribute") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "name", "value"}, "set_attribute mutation");
        field_error) {
      return field_error;
    }
    SetAttributeMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "name", value.name, error) ||
        !required_string(encoded, "value", value.value, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "remove_attribute") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "name"}, "remove_attribute mutation");
        field_error) {
      return field_error;
    }
    RemoveAttributeMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "name", value.name, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_classes") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "classes"}, "set_classes mutation");
        field_error) {
      return field_error;
    }
    SetClassesMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "classes", value.classes, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_utilities") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "utilities"}, "set_utilities mutation");
        field_error) {
      return field_error;
    }
    SetUtilitiesMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "utilities", value.utilities, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_style_number") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "property", "value"},
                            "set_style_number mutation");
        field_error) {
      return field_error;
    }
    SetStyleNumberMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "property", value.property, error) ||
        !required_number(encoded, "value", value.value, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_style_color") {
    if (auto field_error =
            validate_fields(encoded, {"type", "target", "property", "r", "g", "b", "a"},
                            "set_style_color mutation");
        field_error) {
      return field_error;
    }
    SetStyleColorMutation value;
    if (!required_target(encoded, value.target, error) ||
        !required_string(encoded, "property", value.property, error) ||
        !required_number(encoded, "r", value.r, error) ||
        !required_number(encoded, "g", value.g, error) ||
        !required_number(encoded, "b", value.b, error) ||
        !required_number(encoded, "a", value.a, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_binding_number") {
    if (auto field_error =
            validate_fields(encoded, {"type", "name", "value"}, "set_binding_number mutation");
        field_error) {
      return field_error;
    }
    SetBindingInputNumberMutation value;
    if (!required_string(encoded, "name", value.name, error) ||
        !required_number(encoded, "value", value.value, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_binding_bool") {
    if (auto field_error =
            validate_fields(encoded, {"type", "name", "value"}, "set_binding_bool mutation");
        field_error) {
      return field_error;
    }
    SetBindingInputBoolMutation value;
    if (!required_string(encoded, "name", value.name, error) ||
        !required_bool(encoded, "value", value.value, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_binding_string") {
    if (auto field_error =
            validate_fields(encoded, {"type", "name", "value"}, "set_binding_string mutation");
        field_error) {
      return field_error;
    }
    SetBindingInputStringMutation value;
    if (!required_string(encoded, "name", value.name, error) ||
        !required_string(encoded, "value", value.value, error)) {
      return error;
    }
    mutation = std::move(value);
  } else if (type == "set_binding_list") {
    if (auto field_error =
            validate_fields(encoded, {"type", "name", "items"}, "set_binding_list mutation");
        field_error) {
      return field_error;
    }
    SetBindingInputListMutation value;
    if (!required_string(encoded, "name", value.name, error)) {
      return error;
    }
    const auto *items_field = find_field(encoded, "items");
    if (items_field == nullptr || items_field->kind != TOAD_SCRIPT_VALUE_ARRAY) {
      return invalid_effect("Toad effect field 'items' must be an array");
    }
    if (items_field->as.array.count > UiDataContext::kMaxListItems) {
      return {ScriptModuleErrorCode::ResourceLimitExceeded,
              "Toad set_binding_list exceeds maximum list item count"};
    }
    value.value.reserve(items_field->as.array.count);
    for (std::size_t idx = 0; idx < items_field->as.array.count; ++idx) {
      const auto &entry = items_field->as.array.items[idx];
      if (entry.kind != TOAD_SCRIPT_VALUE_RECORD) {
        return invalid_effect("Toad set_binding_list item[" + std::to_string(idx) +
                              "] must be a record");
      }
      UiListItem item;
      std::string fallback_id;
      for (std::size_t f = 0; f < entry.as.record.count; ++f) {
        const auto &field = entry.as.record.entries[f];
        if (field.key.size == 0 || field.key.data == nullptr) {
          return invalid_effect("Toad set_binding_list item field name must be non-empty");
        }
        std::string field_name(field.key.data, field.key.size);
        switch (field.value.kind) {
        case TOAD_SCRIPT_VALUE_STRING: {
          if (field.value.as.string.size > 0 && field.value.as.string.data == nullptr) {
            return invalid_effect("Toad set_binding_list item contains an invalid string view");
          }
          std::string str(field.value.as.string.data ? field.value.as.string.data : "",
                          field.value.as.string.size);
          if (field_name == "key") item.key = str;
          else if (field_name == "id") fallback_id = str;
          item.fields[std::move(field_name)] = std::move(str);
          break;
        }
        case TOAD_SCRIPT_VALUE_BOOL:
          item.fields[std::move(field_name)] = (field.value.as.boolean != 0);
          break;
        case TOAD_SCRIPT_VALUE_INT64: {
          const double num = static_cast<double>(field.value.as.integer);
          if (field_name == "key") item.key = std::to_string(field.value.as.integer);
          else if (field_name == "id") fallback_id = std::to_string(field.value.as.integer);
          item.fields[std::move(field_name)] = num;
          break;
        }
        case TOAD_SCRIPT_VALUE_NUMBER:
          if (!std::isfinite(field.value.as.number)) {
            return invalid_effect("Toad set_binding_list numeric field must be finite");
          }
          item.fields[std::move(field_name)] = field.value.as.number;
          break;
        default:
          return invalid_effect("Toad set_binding_list field '" + field_name +
                                "' must be a string, boolean, or number");
        }
      }
      if (item.key.empty() && !fallback_id.empty()) {
        item.key = std::move(fallback_id);
      }
      value.value.push_back(std::move(item));
    }
    mutation = std::move(value);
  } else {
    return invalid_effect("unknown Toad mutation type '" + type + "'");
  }

  const auto appended = batch.append(std::move(mutation));
  if (!appended) {
    return {ScriptModuleErrorCode::ResourceLimitExceeded, appended.error.message};
  }
  return {};
}

ScriptModuleError append_command(const toad_script_value_view_t &encoded,
                                 ApplicationCommandBatch &batch) {
  if (encoded.kind != TOAD_SCRIPT_VALUE_RECORD) {
    return invalid_effect("Toad command entry must be a record");
  }
  if (auto error =
          validate_fields(encoded, {"request_id", "capability", "operation", "payload"}, "command");
      error) {
    return error;
  }
  ApplicationCommand command;
  ScriptModuleError error;
  if (!required_positive_integer(encoded, "request_id", command.request_id, error) ||
      !required_string(encoded, "capability", command.capability, error) ||
      !required_string(encoded, "operation", command.operation, error) ||
      !required_string(encoded, "payload", command.payload, error)) {
    return error;
  }
  const auto appended = batch.append(std::move(command));
  if (!appended) {
    return {ScriptModuleErrorCode::ResourceLimitExceeded, appended.error.message};
  }
  return {};
}

ScriptModuleError decode_effects(const toad_script_value_view_t &value, ScriptCallResult &output) {
  if (value.kind == TOAD_SCRIPT_VALUE_NULL) {
    return {};
  }
  if (value.kind != TOAD_SCRIPT_VALUE_RECORD) {
    return invalid_effect("Toad callback result must be null or an effect record");
  }
  if (auto error = validate_fields(value, {"mutations", "commands"}, "effect"); error) {
    return error;
  }
  if (const auto *mutations = find_field(value, "mutations"); mutations != nullptr) {
    if (mutations->kind != TOAD_SCRIPT_VALUE_ARRAY) {
      return invalid_effect("Toad effect field 'mutations' must be an array");
    }
    for (std::size_t index = 0; index < mutations->as.array.count; ++index) {
      if (auto error = append_mutation(mutations->as.array.items[index], output.mutations); error) {
        error.message = "mutation[" + std::to_string(index) + "]: " + std::move(error.message);
        return error;
      }
    }
  }
  if (const auto *commands = find_field(value, "commands"); commands != nullptr) {
    if (commands->kind != TOAD_SCRIPT_VALUE_ARRAY) {
      return invalid_effect("Toad effect field 'commands' must be an array");
    }
    for (std::size_t index = 0; index < commands->as.array.count; ++index) {
      if (auto error = append_command(commands->as.array.items[index], output.commands); error) {
        error.message = "command[" + std::to_string(index) + "]: " + std::move(error.message);
        return error;
      }
    }
  }
  return {};
}

bool deny_native_plugin(const char *, void *) { return false; }

int interrupt_adapter(void *user_data) noexcept {
  auto *options = static_cast<ToadControllerOptions *>(user_data);
  if (options == nullptr || options->interrupt == nullptr) {
    return 0;
  }
  try {
    return options->interrupt(options->interrupt_user_data) ? 1 : 0;
  } catch (...) {
    return 1;
  }
}

struct ExportMetadata {
  std::uint32_t min_arity = 0;
  std::uint32_t max_arity = 0;
};

class ToadModule final : public IScriptModule {
public:
  ToadModule(toad_script_ctx_t *context, toad_script_result_t *result,
                    toad_script_module_t *module, toad_script_instance_t *instance,
                    ToadControllerOptions options)
      : context_(context), result_(result), module_(module), instance_(instance), options_(options),
        owner_thread_(std::this_thread::get_id()) {
    toad_script_call_options_init(&call_options_);
    override_if_nonzero(call_options_.max_recursion, options_.call_limits.max_recursion);
    override_if_nonzero(call_options_.max_steps, options_.call_limits.max_steps);
    override_if_nonzero(call_options_.max_loop_iterations,
                        options_.call_limits.max_loop_iterations);
    override_if_nonzero(call_options_.max_host_callbacks, options_.call_limits.max_host_callbacks);
    override_if_nonzero(call_options_.max_result_bytes, options_.call_limits.max_result_bytes);
    if (options_.interrupt != nullptr) {
      call_options_.interrupt = interrupt_adapter;
      call_options_.interrupt_user_data = &options_;
    }
  }

  ~ToadModule() override {
    if (std::this_thread::get_id() != owner_thread_) {
      std::terminate();
    }
    close_or_terminate();
  }

  ScriptResolveResult resolve_export(std::string_view name, ScriptCallbackKind callback) override {
    if (std::this_thread::get_id() != owner_thread_) {
      return {{},
              {ScriptModuleErrorCode::RuntimeFailure,
               "Toad module accessed from a non-owner thread"}};
    }
    if (const auto found = export_cache_.find(std::string(name)); found != export_cache_.end()) {
      if (!arity_matches(found->second, callback)) {
        return {{},
                {ScriptModuleErrorCode::InvalidExport,
                 "Toad export arity does not match its gUIkits callback"}};
      }
      return {found->second, {}};
    }
    toad_script_result_reset(result_);
    toad_script_export_handle_t native_handle = 0;
    const auto status =
        toad_script_instance_resolve_export(instance_, string_view(name), result_, &native_handle);
    if (status == TOAD_SCRIPT_STATUS_NOT_FOUND) {
      return {};
    }
    if (status != TOAD_SCRIPT_STATUS_OK) {
      return {{}, make_error(result_, status, "resolve export")};
    }
    if (native_handle == 0) {
      return {{},
              {ScriptModuleErrorCode::InvalidExport, "Toad returned a zero export handle"}};
    }

    toad_script_export_info_t info{};
    info.struct_size = sizeof(info);
    const auto info_status =
        toad_script_instance_get_export_info(instance_, native_handle, result_, &info);
    if (info_status != TOAD_SCRIPT_STATUS_OK) {
      return {{}, make_error(result_, info_status, "read export metadata")};
    }

    const ScriptExportHandle handle{native_handle};
    export_cache_.emplace(name, handle);
    export_metadata_.emplace(handle.value, ExportMetadata{info.min_arity, info.max_arity});
    if (!arity_matches(handle, callback)) {
      return {{},
              {ScriptModuleErrorCode::InvalidExport,
               "Toad export arity does not match its gUIkits callback"}};
    }
    return {handle, {}};
  }

  ScriptCallResult call(ScriptExportHandle handle, const ScriptCallContext &context) override {
    if (std::this_thread::get_id() != owner_thread_) {
      return {{ScriptModuleErrorCode::RuntimeFailure,
               "Toad module accessed from a non-owner thread"}};
    }
    const auto metadata = export_metadata_.find(handle.value);
    if (!handle || metadata == export_metadata_.end()) {
      return {{ScriptModuleErrorCode::InvalidExport, "unknown Toad export handle"}};
    }

    std::array<toad_script_value_view_t, 1> arguments{};
    std::array<toad_script_record_entry_view_t, 2> target_entries{};
    std::array<toad_script_record_entry_view_t, 2> current_target_entries{};
    std::array<toad_script_record_entry_view_t, 31> event_entries{};
    std::array<toad_script_record_entry_view_t, 5> completion_entries{};
    // Own all backing storage until the synchronous host call returns.
    std::vector<std::array<toad_script_record_entry_view_t, 3>> clause_entries;
    std::vector<toad_script_value_view_t> clause_values;
    std::size_t argument_count = 0;
    ScriptModuleError argument_error;
    if (!make_arguments(context, arguments, argument_count, target_entries, current_target_entries,
                        event_entries, completion_entries, clause_entries, clause_values,
                        argument_error)) {
      return {std::move(argument_error)};
    }
    if (argument_count < metadata->second.min_arity ||
        argument_count > metadata->second.max_arity) {
      return {{ScriptModuleErrorCode::InvalidExport,
               "Toad export arity does not match its gUIkits callback"}};
    }

    toad_script_result_reset(result_);
    const auto status = toad_script_instance_call(instance_, handle.value, arguments.data(),
                                                   argument_count, &call_options_, result_);
    if (status != TOAD_SCRIPT_STATUS_OK) {
      return {make_error(result_, status, "call export")};
    }
    toad_script_value_view_t returned{};
    const auto value_status = toad_script_result_get_value(result_, &returned);
    if (value_status != TOAD_SCRIPT_STATUS_OK) {
      return {make_error(result_, value_status, "read callback result")};
    }
    ScriptCallResult output;
    if (auto error = decode_effects(returned, output); error) {
      return {std::move(error)};
    }
    return output;
  }

private:
  bool arity_matches(ScriptExportHandle handle, ScriptCallbackKind callback) const noexcept {
    const auto found = export_metadata_.find(handle.value);
    if (found == export_metadata_.end()) {
      return false;
    }
    const std::uint32_t expected =
        callback == ScriptCallbackKind::Mount || callback == ScriptCallbackKind::Unmount ? 0 : 1;
    return expected >= found->second.min_arity && expected <= found->second.max_arity;
  }

  static bool make_arguments(
      const ScriptCallContext &context, std::array<toad_script_value_view_t, 1> &arguments,
      std::size_t &argument_count, std::array<toad_script_record_entry_view_t, 2> &target_entries,
      std::array<toad_script_record_entry_view_t, 2> &current_target_entries,
      std::array<toad_script_record_entry_view_t, 31> &event_entries,
      std::array<toad_script_record_entry_view_t, 5> &completion_entries,
      std::vector<std::array<toad_script_record_entry_view_t, 3>> &clause_entries,
      std::vector<toad_script_value_view_t> &clause_values,
      ScriptModuleError &error) {
    switch (context.callback) {
    case ScriptCallbackKind::Mount:
    case ScriptCallbackKind::Unmount:
      argument_count = 0;
      return true;
    case ScriptCallbackKind::Frame:
      arguments[0] = number_value(context.delta_seconds);
      argument_count = 1;
      return true;
    case ScriptCallbackKind::ServiceCompletion: {
      if (context.service_completion == nullptr) {
        error = {ScriptModuleErrorCode::RuntimeFailure,
                 "gUIkits service completion callback is missing its snapshot"};
        return false;
      }
      if (context.service_completion->script_request_id >
          static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
        error = {ScriptModuleErrorCode::ResourceLimitExceeded,
                 "gUIkits service request ID exceeds Toad int64 range"};
        return false;
      }
      const char *status = completion_status_name(context.service_completion->status);
      if (status == nullptr) {
        error = {ScriptModuleErrorCode::RuntimeFailure,
                 "gUIkits service completion has an invalid status"};
        return false;
      }
      completion_entries = {
          record_entry("request_id", integer_value(static_cast<std::int64_t>(
                                         context.service_completion->script_request_id))),
          record_entry("status", text_value(status)),
          record_entry("payload", text_value(context.service_completion->payload)),
          record_entry("error_code", text_value(context.service_completion->error_code)),
          record_entry("error_message", text_value(context.service_completion->error_message))};
      arguments[0].kind = TOAD_SCRIPT_VALUE_RECORD;
      arguments[0].as.record = {completion_entries.data(), completion_entries.size()};
      argument_count = 1;
      return true;
    }
    case ScriptCallbackKind::Event:
      break;
    }
    if (context.event == nullptr) {
      error = {ScriptModuleErrorCode::RuntimeFailure,
               "gUIkits event callback is missing its event snapshot"};
      return false;
    }
    const char *kind_name = event_kind_name(context.event->event);
    if (kind_name == nullptr) {
      error = {ScriptModuleErrorCode::RuntimeFailure,
               "gUIkits event callback has an invalid event kind"};
      return false;
    }
    const UiHandle &current_target =
        context.event->current_target ? context.event->current_target : context.event->target;
    if (context.event->target.generation >
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        current_target.generation >
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
      error = {ScriptModuleErrorCode::ResourceLimitExceeded,
               "gUIkits event target generation exceeds Toad int64 range"};
      return false;
    }

    if (context.event->key_input_id >
        static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
      error = {ScriptModuleErrorCode::ResourceLimitExceeded,
               "gUIkits key input ID exceeds Toad int64 range"};
      return false;
    }

    target_entries = {record_entry("id", text_value(context.event->target.id)),
                      record_entry("generation", integer_value(static_cast<std::int64_t>(
                                                     context.event->target.generation)))};
    toad_script_value_view_t target{};
    target.kind = TOAD_SCRIPT_VALUE_RECORD;
    target.as.record = {target_entries.data(), target_entries.size()};

    current_target_entries = {record_entry("id", text_value(current_target.id)),
                              record_entry("generation", integer_value(static_cast<std::int64_t>(
                                                             current_target.generation)))};
    toad_script_value_view_t current_target_value{};
    current_target_value.kind = TOAD_SCRIPT_VALUE_RECORD;
    current_target_value.as.record = {current_target_entries.data(), current_target_entries.size()};

    const auto &clauses = context.event->composition_clauses;
    clause_entries.resize(clauses.size());
    clause_values.resize(clauses.size());
    for (std::size_t i = 0; i < clauses.size(); ++i) {
      const auto &clause = clauses[i];
      const char *attribute = composition_attribute_name(clause.attribute);
      if (!attribute) {
        error = {ScriptModuleErrorCode::RuntimeFailure,
                 "gUIkits composition clause has an invalid attribute"};
        return false;
      }
      constexpr auto max_integer = (std::numeric_limits<std::int64_t>::max)();
      if (clause.begin > static_cast<std::uint64_t>(max_integer) ||
          clause.end > static_cast<std::uint64_t>(max_integer)) {
        error = {ScriptModuleErrorCode::ResourceLimitExceeded,
                 "gUIkits composition offset exceeds Toad int64 range"};
        return false;
      }
      auto &entries = clause_entries[i];
      entries = {
          record_entry("begin", integer_value(static_cast<std::int64_t>(clause.begin))),
          record_entry("end", integer_value(static_cast<std::int64_t>(clause.end))),
          record_entry("attribute", text_value(attribute))};
      auto &value = clause_values[i];
      value.kind = TOAD_SCRIPT_VALUE_RECORD;
      value.as.record = {entries.data(), entries.size()};
    }
    toad_script_value_view_t composition_clauses{};
    composition_clauses.kind = TOAD_SCRIPT_VALUE_ARRAY;
    composition_clauses.as.array = {clause_values.data(), clause_values.size()};

    const auto &item = context.event->item;
    event_entries = {
        record_entry("kind", text_value(kind_name)),
        record_entry("target", target),
        record_entry("current_target", current_target_value),
        record_entry("x", number_value(context.event->x)),
        record_entry("y", number_value(context.event->y)),
        record_entry("delta_x", number_value(context.event->delta_x)),
        record_entry("delta_y", number_value(context.event->delta_y)),
        record_entry("button", integer_value(context.event->button)),
        record_entry("key", integer_value(context.event->key)),
        record_entry("native_scancode", integer_value(context.event->native_scancode)),
        record_entry("key_name", text_value(context.event->key_name)),
        record_entry("shifted_key_name", text_value(context.event->shifted_key_name)),
        record_entry("base_layout_key", integer_value(context.event->base_layout_key)),
        record_entry("key_input_id", integer_value(static_cast<std::int64_t>(context.event->key_input_id))),
        record_entry("composition_observed", bool_value(context.event->composition_observed)),
        record_entry("repeat", bool_value(context.event->repeat)),
        record_entry("modifiers", integer_value(context.event->modifiers)),
        record_entry("text", text_value(context.event->text)),
        record_entry("value", text_value(context.event->text)),
        record_entry("composition_text", text_value(context.event->composition_text)),
        record_entry("composition_caret", integer_value(context.event->composition_caret
            ? static_cast<std::int64_t>(*context.event->composition_caret) : -1)),
        record_entry("composition_clauses", composition_clauses),
        record_entry("timestamp_ms", number_value(context.event->timestamp_ms)),
        record_entry("handled", bool_value(context.event->handled)),
        record_entry("propagate", bool_value(context.event->propagate)),
        record_entry("target_valid", bool_value(static_cast<bool>(context.event->target))),
        record_entry("current_target_valid", bool_value(static_cast<bool>(current_target))),
        record_entry("item_present", bool_value(item.has_value())),
        record_entry("item_id", text_value(item ? std::string_view(item->id) : std::string_view{})),
        record_entry("series_id", text_value(item ? std::string_view(item->series) : std::string_view{})),
        record_entry("item_value", number_value(item ? item->value : 0.0))};
    arguments[0].kind = TOAD_SCRIPT_VALUE_RECORD;
    arguments[0].as.record = {event_entries.data(), event_entries.size()};
    argument_count = 1;
    return true;
  }

  void close_or_terminate() noexcept {
    if (instance_ != nullptr) {
      toad_script_result_reset(result_);
      if (toad_script_instance_destroy(instance_, result_) != TOAD_SCRIPT_STATUS_OK) {
        std::terminate();
      }
      instance_ = nullptr;
    }
    if (module_ != nullptr) {
      toad_script_result_reset(result_);
      if (toad_script_module_destroy(module_, result_) != TOAD_SCRIPT_STATUS_OK) {
        std::terminate();
      }
      module_ = nullptr;
    }
    if (result_ != nullptr) {
      toad_script_result_destroy(result_);
      result_ = nullptr;
    }
    if (context_ != nullptr) {
      toad_script_free(context_);
      context_ = nullptr;
    }
  }

  toad_script_ctx_t *context_ = nullptr;
  toad_script_result_t *result_ = nullptr;
  toad_script_module_t *module_ = nullptr;
  toad_script_instance_t *instance_ = nullptr;
  ToadControllerOptions options_;
  toad_script_call_options_t call_options_{};
  std::thread::id owner_thread_;
  std::unordered_map<std::string, ScriptExportHandle> export_cache_;
  std::unordered_map<std::uint64_t, ExportMetadata> export_metadata_;
};

void destroy_partial_or_terminate(toad_script_ctx_t *context, toad_script_result_t *result,
                                  toad_script_module_t *module,
                                  toad_script_instance_t *instance) noexcept {
  if (instance != nullptr) {
    toad_script_result_reset(result);
    if (toad_script_instance_destroy(instance, result) != TOAD_SCRIPT_STATUS_OK) {
      std::terminate();
    }
  }
  if (module != nullptr) {
    toad_script_result_reset(result);
    if (toad_script_module_destroy(module, result) != TOAD_SCRIPT_STATUS_OK) {
      std::terminate();
    }
  }
  if (result != nullptr) {
    toad_script_result_destroy(result);
  }
  if (context != nullptr) {
    toad_script_free(context);
  }
}

} // namespace

ToadModuleCreateResult
create_toad_controller_module(std::string_view source, std::string_view module_name,
                                     ToadControllerOptions options) {
  toad_script_ctx_t *context = nullptr;
  toad_script_result_t *result = nullptr;
  toad_script_module_t *module = nullptr;
  toad_script_instance_t *instance = nullptr;
  try {
    context = toad_script_init_with_plugin_authorizer(TOAD_SCRIPT_INIT_DEFAULT,
                                                       deny_native_plugin, nullptr);
    if (context == nullptr) {
      return {
          {},
          {ScriptModuleErrorCode::ResourceLimitExceeded, "unable to create Toad context"}};
    }
    auto status = toad_script_result_create(context, &result);
    if (status != TOAD_SCRIPT_STATUS_OK) {
      destroy_partial_or_terminate(context, result, module, instance);
      return {{}, {map_status(status), "unable to create Toad result storage"}};
    }

    toad_script_module_options_t module_options{};
    toad_script_module_options_init(&module_options);
    module_options.module_name = string_view(module_name);
    override_if_nonzero(module_options.max_source_bytes, options.compile_limits.max_source_bytes);
    override_if_nonzero(module_options.max_ast_nodes, options.compile_limits.max_ast_nodes);
    override_if_nonzero(module_options.max_imports, options.compile_limits.max_imports);
    override_if_nonzero(module_options.max_exports, options.compile_limits.max_exports);
    override_if_nonzero(module_options.max_string_bytes, options.compile_limits.max_string_bytes);
    status =
        toad_script_module_compile(context, string_view(source), &module_options, result, &module);
    if (status != TOAD_SCRIPT_STATUS_OK) {
      auto error = make_error(result, status, "compile module");
      destroy_partial_or_terminate(context, result, module, instance);
      return {{}, std::move(error)};
    }

    toad_script_instance_options_t instance_options{};
    toad_script_instance_options_init(&instance_options);
    instance_options.mode = options.execution_mode == ToadExecutionMode::Jit
                                ? TOAD_SCRIPT_EXEC_JIT
                                : TOAD_SCRIPT_EXEC_INTERPRETER;
    override_if_nonzero(instance_options.max_retained_bytes,
                        options.instance_limits.max_retained_bytes);
    override_if_nonzero(instance_options.max_stack_bytes, options.instance_limits.max_stack_bytes);
    override_if_nonzero(instance_options.max_recursion, options.instance_limits.max_recursion);
    override_if_nonzero(instance_options.max_globals, options.instance_limits.max_globals);
    override_if_nonzero(instance_options.max_value_depth, options.instance_limits.max_value_depth);
    override_if_nonzero(instance_options.max_value_nodes, options.instance_limits.max_value_nodes);
    override_if_nonzero(instance_options.max_result_bytes,
                        options.instance_limits.max_result_bytes);
    status = toad_script_instance_create(module, &instance_options, result, &instance);
    if (status != TOAD_SCRIPT_STATUS_OK) {
      auto error = make_error(result, status, "create module instance");
      destroy_partial_or_terminate(context, result, module, instance);
      return {{}, std::move(error)};
    }

    return {std::make_unique<ToadModule>(context, result, module, instance, options), {}};
  } catch (const std::exception &exception) {
    destroy_partial_or_terminate(context, result, module, instance);
    return {{},
            {ScriptModuleErrorCode::ResourceLimitExceeded,
             std::string("Toad adapter allocation failed: ") + exception.what()}};
  } catch (...) {
    destroy_partial_or_terminate(context, result, module, instance);
    return {{},
            {ScriptModuleErrorCode::RuntimeFailure,
             "Toad adapter failed with an unknown exception"}};
  }
}

} // namespace gUIkits
