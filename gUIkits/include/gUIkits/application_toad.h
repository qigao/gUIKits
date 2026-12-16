#pragma once

#include "gUIkits/application.h"
#include "gUIkits/controller_toad.h"

namespace gUIkits {

/// Returns a source-backed Toad factory for DesktopApplicationBuilder.
/// Native Toad plugins remain denied by the controller adapter.
ScriptModuleFactory
make_toad_desktop_module_factory(ToadControllerOptions options = {});

} // namespace gUIkits
