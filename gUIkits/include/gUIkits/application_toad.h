#pragma once

#include <gUIkits/export.h>

#include <gUIkits/application/application.h>
#include "gUIkits/controller_toad.h"

namespace gUIkits {

/// Returns a source-backed Toad factory for DesktopApplicationBuilder.
/// Native Toad plugins remain denied by the controller adapter.
GUIKITS_TOAD_API ScriptModuleFactory
make_toad_desktop_module_factory(ToadControllerOptions options = {});

} // namespace gUIkits
