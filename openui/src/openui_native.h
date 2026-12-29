#pragma once

#include "openui_internal.h"

namespace openui::detail {

struct NativeProp {
  const char* key;
  const char* type;
  bool optional = false, binding = false;
};

struct NativeSignature {
  std::string name, native;
  std::vector<NativeProp> props;
  bool raw = false;
  bool field() const { return native == "input" || native == "select" || native == "checkbox"; }
};

const NativeSignature* native_signature(std::string_view name);
const NativeSignature* registered_component(const NativeComponents& components, std::string_view name);

// Preserve positional argument order. Serializing the entire schema through
// the JSON object type would sort property names alphabetically.
struct ComponentSchema {
  std::string properties, definitions;
  void add(std::string_view name, const std::string& definition);
  std::string dump() const;
};
void add_react_schema(ComponentSchema& schema, const NativeComponents& components, bool display_only);
std::string library_schema(OpenUILibrary profile, const NativeComponents& components, bool display_only = false);
std::string native_signatures(OpenUILibrary profile, const NativeComponents& components, bool display_only);

} // namespace openui::detail
