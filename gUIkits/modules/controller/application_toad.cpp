#include "gUIkits/application_toad.h"

#include <utility>

namespace gUIkits {

ScriptModuleFactory make_toad_desktop_module_factory(ToadControllerOptions options) {
  return [options](std::string_view source, std::string_view module_name) mutable {
    auto created = create_toad_controller_module(source, module_name, options);
    return ScriptModuleFactoryResult{std::move(created.module), std::move(created.error)};
  };
}

} // namespace gUIkits
