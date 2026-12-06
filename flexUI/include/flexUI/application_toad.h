#pragma once

#include "flexUI/application.h"
#include "flexUI/controller_toad.h"

namespace flexUI {

/// Returns a source-backed Toad factory for DesktopApplicationBuilder.
/// Native Toad plugins remain denied by the controller adapter.
ScriptModuleFactory
make_toad_desktop_module_factory(ToadControllerOptions options = {});

} // namespace flexUI
