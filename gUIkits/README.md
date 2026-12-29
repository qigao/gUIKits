# gUIkits source guide

Start with the [repository build instructions](../README.md#build-with-slate) for SDK setup
and the [architecture guide](docs/ARCHITECTURE.md) for library boundaries.

The [streaming Markdown and OpenUI library](../openui/README.md)
renders gUIkits controls and gCharts in an agent response. See the
[design](../openui/docs/AGENT_STREAMING_UI_DESIGN.md) for the schemas and sample messages.
Run the [interactive desktop demo](../openui/examples/agent_stream/README.md) to review
form submissions and stream a filtered chart and table.

## C++ headers

Include the header that declares each type. For example, use
[`<gUIkits/core/box.h>`](include/gUIkits/core/box.h) for `Box` and
[`<gUIkits/components/button_widget.h>`](include/gUIkits/components/button_widget.h)
for `ButtonWidget`. Link `gUIkits` for both.
To enable desktop XML tags, register them before compiling the window's document.

```cpp
#include <gUIkits/components/desktop_commands.h>
#include <gUIkits/components/registry.h>
#include <memory>

int main() {
  auto registry = gUIkits::components::standard_registry();
  auto commands = std::make_shared<gUIkits::DesktopCommands>();
  if (gUIkits::components::register_desktop_controls(registry, commands)) return 1;
  return registry.contains("desktop-toolbar") ? 0 : 1;
}
```

Application builders, window hosts and scripting adapters have separate headers and targets.
Link [`gUIkits_presets`](modules/presets/) and include the specific style layer
when using DaisyUI, shadcn or Mobile UI.

## Adaptive desktop rendering

Set `config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Adaptive` to
follow the display refresh rate during interaction and wait for work at rest.
Use `config.adaptive_idle_interval_seconds` if a script needs periodic ticks
without input. [Desktop scheduling](docs/GUIKITS_DESKTOP_DESIGN.md#桌面帧调度)
covers timing, caret wakes, minimization and manual pumping.

## Motion in custom widgets

The [desktop control guide](docs/DESKTOP_CONTROLS_AND_RENDERING_DESIGN.md#motion-and-desktop-input)
covers the built-in transitions for trees, menus, toolbars, tabs, dialogs and
list reordering. Use `transition: none` to disable an individual transition.

Desktop and mobile widgets can share the same [Motion](modules/motion/) playback
groups. Let Toad change `data-motion-run` on a user action or data update. Use
CSS for timing and easing, then sample `gUIkits::motion::progress(element)` in
custom drawing and hit testing. The [gChart walkthrough](docs/MOTION_DESIGN.md#让-gchart-和说明文字同步播放)
shows how a plot and caption stay synchronized without a second frame loop.

## Source and test map

| Work area | Implementation | Tests |
| --- | --- | --- |
| Elements, layout, events, widget contracts and frame scheduling | [src/core](src/core/) | [tests/core](tests/core/) |
| XML, document instantiation, bindings and keyed repetition | [src/document](src/document/) | [tests/document](tests/document/) |
| Style resolution, typed values and theme assets | [src/style](src/style/) and [Tailwind compiler](modules/tailwindcss/) | [tests/style](tests/style/) |
| Motion timelines and playback groups | [Motion](modules/motion/) and [Box](src/core/box.cpp) | [Motion tests](modules/motion/test_motion.cpp) and [Toad chart playback](tests/charts/test_guikits_chart_dynamic_toad.cpp) |
| DaisyUI, shadcn and Mobile UI style layers | [modules/presets](modules/presets/) | [preset tests](modules/presets/tests/) |
| Render commands, validation and submission | [src/render](src/render/) and [shared graphics](../shared/graphics/) | [tests/render](tests/render/) and [graphics tests](../shared/graphics/tests/) |
| Text layout, Unicode, editing and syntax highlighting | [src/text](src/text/) | [tests/text](tests/text/) |
| Widgets, component registration and C++ view reconciliation | [src/components](src/components/) | [tests/components](tests/components/) |
| Application, service and Toad adapters | [controller](modules/controller/) and [services](modules/services/) | [tests/application](tests/application/) and [chart integration](tests/charts/) |
| Window input, native host and terminal integration | [desktop](modules/desktop/) and [Tango](modules/tango/) | [tests/hosts](tests/hosts/) |
| Native plugin loading and validation | [plugin host](modules/plugin_host/) | [tests/plugins](tests/plugins/) |

For example, follow a wheel event from [event dispatch](src/core/event_dispatcher.cpp)
through the [virtual tree](src/components/desktop/virtual_tree_widget.cpp) to
[frame invalidation](src/core/box.cpp) and [render submission](src/render/render_manager.cpp).
The [renderer tests](tests/render/test_render_semantics.cpp) check damage regions and wheel boundaries.

## Adding a component

1. Put the public header in [include/gUIkits/components](include/gUIkits/components/).
2. Put the implementation under [src/components](src/components/). The folders
   `basic`, `selection`, `collections`, `feedback` and `content` match the
   [registry groups](include/gUIkits/components/registry.h). Shared private helpers
   live in `common`. Optional style layers live in [modules/presets](modules/presets/).
3. Register ordinary XML tags in [registry.cpp](src/components/registry.cpp).
   The [desktop controls](docs/DESKTOP_CONTROLS_AND_RENDERING_DESIGN.md#desktop-controls)
   have their own [opt-in registry](src/components/desktop/desktop_registry.cpp).
   Window integration belongs in [modules/desktop](modules/desktop/).
4. List the source in [module.json](module.json) and add coverage under
   [tests/components](tests/components/). Register new test targets in
   [tests/module.json](tests/module.json). Build target names are independent of paths.

## Running focused tests

From the repository root on Windows, use the configured Slate preset.

```powershell
slate test --preset windows-llvm-mingw --targets test_desktop_controls test_widget_registry test_render_semantics
```

The [highlighter ownership test](tests/text/highlighter/) has a small standalone Slate
project for the platform matrix and Linux ThreadSanitizer. It needs only a C++17 toolchain.

```sh
slate test --root gUIkits/tests/text/highlighter --target test_highlighter_factory
slate test --root gUIkits/tests/text/highlighter --target test_highlighter_factory_tsan  # Linux
```
