# gUIKits

gUIKits is a native C/C++ UI and charting stack built around **gUIkits**, **gCanvas**,
and **Tango**. Current applications use XML, native component presets, the Tailwind utility
catalog, and Toad controllers without requiring a browser runtime.

gUIkits supports typed Native Tailwind paint and gCanvas Shader/Material
replay in the desktop editor, including image tint, group opacity, and
Gaussian blur. The broader authoring and effect contracts are tracked in
[#17](https://github.com/qigao/gUIKits/issues/17) and
[#414](https://github.com/qigao/gUIKits/issues/414).

See the [native Tailwind examples](gUIkits/examples/README.md) for desktop and terminal applications.
For Android and iOS, start with the [mobile porting guide](gUIkits/docs/MOBILE_PORTING.md).
The [feature recipes](gUIkits/docs/MOBILE_FEATURES.md) cover Markdown, fonts,
threading, saves, reminders and power management.
See [release checks](gUIkits/docs/RELEASE_CHECKS.md) for Windows GPU lifecycle
tests, Android device tests and release bundles.
ToadStudio now lives in the Lucid repository under `ToadStudio/`.

## Application authoring and ownership

- **XML** describes UI structure and static properties; gUIkits compiles it into an
  immutable `CompiledUiProgram` before instantiation.
- **Styles** use native presets and Tailwind utilities. Presets contain ordered
  assignments and conditions for tags, IDs, classes, attributes, states and ancestry.
  Both feed the same Element tree and property registry. The desktop SDK accepts native style presets through
  `DesktopApplicationBuilder::style_layer` or `Box::load_style_layer`.
- **Toad** controllers receive typed event snapshots and request bounded
  UI mutations and service commands. The architecture keeps Element pointers,
  renderer access, and GPU resources in the native host.
- **gUIkits** owns the Element tree, computed style, widgets, layout, and application
  candidate publication. A failed reload must leave the active instance intact.
  Its Flexbox calculation lives in the shared `layout` target, and its CSS
  Grid implementation lives in gUIkits.
- **Salts::Unicode** supplies strict UTF-8 scanning, versioned Unicode properties,
  and text boundaries. gUIkits owns typography and editing policy above them.
- **gCanvas** owns canvas/window/GPU drawing resources and consumes rendering
  commands; application semantics remain in gUIkits.
- **Tango** provides the terminal renderer for the optional `gUIkits_tango` target.
  The application owns its terminal and input loop. For headless rendering,
  it can supply a Tango cell buffer instead.

The current implementation and remaining work follow these ownership rules.

| Area | Current implementation | Remaining work |
| --- | --- | --- |
| Unicode/text | Strict scalar scanning, emoji property/presentation separation, grapheme-based approximate layout, and XML UTF-8 admission | Real shaping/measurement integration, editable grapheme geometry, complete application boundary coverage ([#15](https://github.com/qigao/gUIKits/issues/15)) |
| XML | Registered content preflight, anonymous nodes, natural text, strict UTF-8 admission, and real headless load/reload regressions | Complete property/event/binding schemas, stable internal identity, precise decoded-text source maps, and ordered mixed content ([#16](https://github.com/qigao/gUIKits/issues/16)) |
| CSS/Tailwind | Native utility catalog, component presets and typed paint | Native layout, general style migration, and broader effect admission ([#17](https://github.com/qigao/gUIKits/issues/17)) |
| Desktop delivery | Native application/controller code using the current Toad Host ABI v1 | SDK/runtime qualification ([#411](https://github.com/qigao/gUIKits/issues/411)), supported installed distributions/platforms, and physical-GPU qualification ([#31](https://github.com/qigao/gUIKits/issues/31)) |
| Programmable effects | Released gCanvas shader assets, Shader/Material image tint, and isolated Gaussian layers | Broader backend effect coverage and resource contracts ([#414](https://github.com/qigao/gUIKits/issues/414)) |

See the [architecture](gUIkits/docs/ARCHITECTURE.md),
[next SDK migration guide](gUIkits/docs/APP_MIGRATION.md),
[standalone C++ Motion library](gUIkits/modules/motion/README.md),
[gestures and navigation](gUIkits/modules/interaction/README.md),
[motion design](gUIkits/docs/MOTION_DESIGN.md),
[XML/CSS/Toad decision](gUIkits/docs/XML_CSS_TOAD_ARCHITECTURE.md),
[desktop design](gUIkits/docs/GUIKITS_DESKTOP_DESIGN.md),
[controller design](gUIkits/docs/TOAD_CONTROLLER_DESIGN.md), and
[current utility JIT design](gUIkits/docs/TAILWIND_JIT_DEFAULT_DESIGN.md).
The migration proposals cover [Native Tailwind and backend effects](gUIkits/docs/TAILWIND_NATIVE_BACKENDS_DESIGN.md)
and the [XML component module schema](gUIkits/docs/XML_COMPONENT_MODULE_SCHEMA_DESIGN.md).
The application umbrella is [#1](https://github.com/qigao/gUIKits/issues/1).

## Major modules

- [`gUIkits/`](gUIkits/README.md): declarative UI, widgets, native styles, text, events, and application/controller runtime. See the [source and test map](gUIkits/README.md#source-and-test-map) to locate a feature.
- [`shared/`](shared/README.md) contains graphics backends, the scene tree, layout,
  expressions, the task runtime and Markdown support.
- gView provides gCanvas for native rendering and windows, gLayout for graph layout, and Tango for terminal UI. [gView repository](https://github.com/qigao/gView)
- [`shared/markdown/`](shared/markdown/README.md) provides the SaltsBase
  Markdown adapter, UI/CMeta projection and desktop renderer.
- [`openui/`](openui/README.md) maps streaming Markdown and OpenUI Lang to native
  gUIkits controls and gCharts plots.
- [`charts/`](charts/README.md) contains the gChart engine, Mermaid, DOT,
  Infographic and reusable chart frames. See the [Mermaid guide](charts/mermaid/README.md)
  and [chart composition design](gUIkits/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).


## Shared C++ namespaces

Shared types live in `gUIkits::graphics`, `gUIkits::layout`,
`gUIkits::expression`, and `gUIkits::tree`. Use `<gUIkits/tree/node.h>`
for scene nodes and `<gUIkits/ui_core.h>`, `<gUIkits/markdown_c11.h>`, or
`<gUIkits/markdown_html.h>` for the C adapters. Rebuild C++ consumers
after updating their namespace qualifiers and include paths. The public
C function names and saved chart formats are unchanged.

## Build with Slate

The native build uses Slate 0.1.28 or newer, Ninja, and one vcpkg installation per compiler
ABI. `slate.json` imports `share/slate/<target>/pkg.json` directly from gView,
SaltsBase, CMeta, SaltsUtils, and Toad. Use SDKs built for the same platform and
compiler ABI and satisfy the versions recorded in their package metadata.

### Windows x64

Put Slate, Ninja, CMake 3.24 or newer, re2c, pkgconf, Python 3.12+, Git, and curl on `PATH`.
Use Qigao LLVM-MinGW and the `qigao-x64-windows-llvm-mingw` overlay
triplet and matching vcpkg from vcpkg-cache v0.1.9. Set the compiler and vcpkg paths, and copy
`.env.example` to `.env`. Set each SDK root to its installed prefix.
[LLVM-MinGW and vcpkg triplets](https://github.com/qigao/vcpkg-cache/tree/v0.1.9)

```powershell
if (!(Test-Path -LiteralPath .env)) { Copy-Item .env.example .env }
$env:LLVM_MINGW_ROOT = 'C:/tools/llvm-mingw'
$env:VCPKG_ROOT = 'C:/tools/qigao-vcpkg-04a9d8e'
$env:VCPKG_CACHE_REPOSITORY_ROOT = 'C:/tools/vcpkg-cache'
$env:LLVM_MINGW_HOST_DEPENDENCY_TOOLCHAIN_FILE = "$env:LLVM_MINGW_ROOT/qigao-host-toolchain.cmake"
$env:LLVM_MINGW_DEPENDENCY_TOOLCHAIN_FILE = "$env:LLVM_MINGW_ROOT/qigao-product-toolchain.cmake"
$env:QIGAO_PKGCONF_VERSION = (& pkgconf --version)
$env:PATH = "$env:LLVM_MINGW_ROOT/bin;$env:PATH"

slate exec restore-lemon
slate exec restore-gcanvas
slate exec restore-sdks -- --sdk build/sdk/windows-llvm-mingw-x64 --profile windows-llvm-mingw-x64 --packages salts-base cmeta salts-utils toad
slate exec restore-dependencies -- --triplet=qigao-x64-windows-llvm-mingw --host-triplet=qigao-x64-windows-llvm-mingw --overlay-triplets=C:/tools/vcpkg-cache/triplets

slate doctor --preset windows-llvm-mingw
slate build --preset windows-llvm-mingw
slate test --preset windows-llvm-mingw
```

Use `slate test --preset windows-llvm-mingw --list` to see the registered tests,
or add `--label charts`, `--label tango`, or `--label xml-runtime` to run
a suite. GPU tests use a display and a compatible Vulkan driver.

Slate presets select the OS and compiler. Omit `--preset` for automatic host
selection (`native`), or choose `windows-llvm-mingw`, `linux-clang`,
`macos-clang`, `android-ndk-arm64` or `ios-clang-arm64`. Choose applications
with `--target`. See [build options and migration](tools/slate/README.md)
for media, iOS renderers, Lucid and Linux sanitizers.

### Desktop SDK

Restore the [gView v0.0.18 SDK](https://github.com/qigao/gView/releases/tag/v0.0.18)
with `slate exec restore-gcanvas`. On Windows, set `GCANVAS_SDK_ROOT` to
`build/dependencies/gcanvas-sdk-0.0.18/windows-x64`. Update any existing
local override when upgrading. The desktop host requires `Window::refresh_rate_hz()`,
`Window::is_minimized()` and Vulkan device leases in the gCanvas SDK.

The prebuilt SDK uses Vulkan for rendering and GLFW for windowing, input
and surface creation. The SDK checker rejects Windows builds carrying an
OpenGL backend or GLAD.

Use the same platform preset for development and SDK distribution.
See the [style migration guide](gUIkits/docs/APP_MIGRATION.md#原生样式迁移)
for the new loading, replacement and error handling APIs.
Install into a fresh prefix when moving from a previous SDK. The
public shared libraries have matching `share/slate/<target>/pkg.json` files.
Link the targets used by your application and deploy their runtime dependencies.

```powershell
slate install --preset windows-llvm-mingw --targets gUIkits gUIkits_presets gUIkits_toad gUIkits_platform gUIkits_host gcanvas_renderer gCharts markdown openui --components runtime,dev --prefix out/desktop-sdk/windows-x64
python tools/slate/check_shared_sdk.py out/desktop-sdk/windows-x64
```

| Target | Provides |
| --- | --- |
| `gUIkits` | Element tree, XML, binding, layout, styling, [component groups](gUIkits/docs/APP_MIGRATION.md#选择组件), desktop controls and application lifecycle |
| `gUIkits_motion` | Static timeline and spring functions for direct animation sampling |
| `gcanvas_renderer` | Optional static adapter for a caller-owned gCanvas context. Install it explicitly for offscreen rendering tests. |
| `gUIkits_presets` | Optional static library for [DaisyUI, shadcn and Mobile UI](gUIkits/modules/presets/) |
| `gUIkits_toad` | Optional Toad script adapter |
| `gUIkits_platform` | Default application dependency. Desktop packages link the static host and load the shared UI core. |
| `gUIkits_host` | Shared desktop host with gCanvas input and window binding |
| `gUIkits_host_static` | Desktop implementation selected by `gUIkits_platform` |
| `gCharts` | Charts, Infographic, Mermaid and DOT, including the existing `gChart` C++ API |
| `markdown` | [Desktop Markdown](shared/markdown/README.md#native-preview) with local images, diagrams and streaming charts |
| `openui` | [Streaming agent responses](openui/README.md) with OpenUI Lang, Markdown, gUIkits controls and gCharts |

Link `openui` and include `<openui/openui.h>`. `openui::Stream`
accepts UTF-8 chunks and publishes immutable snapshots. Pass a Box and an
empty element to mount it in an existing desktop application. To try a
[complete document](openui/docs/agent_streaming_ui/streaming.md), run
[`guikits_agent_stream --markdown`](openui/examples/agent_stream/README.md#stream-a-markdown-document).

Link one host per desktop app. Use `gUIkits_platform` for the default host or
`gUIkits` and `gUIkits_host` for a shared host. Keep UI plugins on `gUIkits` so the app owns
the window. The SDK command above includes both choices for distribution.

Within this workspace, Android and iOS arm64 select their native presentation
adapters and a static UI core through the same `gUIkits_platform` target.
See [mobile linking](gUIkits/docs/MOBILE_PORTING.md#define-the-shared-screen).

Link the `gCharts` target and include the specific headers you use, such as
`<gChart/gChart.h>` for the chart API or `<gChart/markdown_chart.h>` for
the Markdown factories in `gChart::api`.

The SDK includes the standalone `gUIkits_motion` archive and `gUIkits_interaction` headers. Windows development
files include MinGW import libraries (`*.dll.a`). Applications using the optional
style layers must link `gUIkits_presets` and rebuild when migrating from an earlier SDK.

For Windows deployment, let Slate resolve the runtime dependencies from
the matching gCanvas, Salts and Toad SDKs. Copying only this SDK's `bin`
directory leaves out external dependencies such as `glfw3.dll`,
`libfreetype.dll`, `libplutosvg.dll`, `libplutovg.dll`, `libsalts.dll`,
`libunicode.dll` and `toad_script.dll`. Lucid's portable ZIP includes them.

Set Lucid's `GUIKITS_SDK_ROOT` to the installed prefix.

`slate exec restore-lemon` installs the locked `Qigao.Lemon.Binary` package for
the build host. Supply a GitHub Packages read token through `GH_TOKEN` for the
download, or pass a cached package with `-- --archive path/to/package.nupkg`.
If you use a different host or install location, set `LEMON_ROOT` to the
payload root printed by the restore command.

Consumers import the installed `share/slate/<target>/pkg.json` files.

### Focused validation

- Run the chart adapter tests against the published gLayout SDK with
  `slate test --root .ci/glayout` after `slate exec restore-gcanvas`. The gView
  release matrix qualifies the gLayout algorithms.
- Tango's source and native tests live in gView. From that checkout, run
  `slate test --preset tango-mingw --label tango` on Windows or use the `tango`
  preset on Linux and macOS. gUIkits uses the installed Tango SDK for its integration tests.
- Linux CI uses `slate exec with-options -- test --preset linux-clang --sanitize address,undefined --label xml-runtime` after
  restoring the Linux SDKs and vcpkg packages. The same command supports the
  `flowchart`, `parser`, `animation`, `unicode`, and `measurement` labels.
  [Linux CI setup](.github/workflows/runtime-conformance.yml)

### SDK pins

`slate exec restore-gcanvas` installs the pinned desktop gView SDK with
gCanvas, gLayout, and Tango. Set `GCANVAS_SDK_ROOT` to the platform prefix
printed by the restore command. Use the matching SaltsBase and CMeta SDKs
pinned in [`tools/slates/SDKReleases.json`](tools/slates/SDKReleases.json).

The root `vcpkg.json` pins the remaining native packages.
`slate exec restore-dependencies` stages the Tree-sitter CLI overlay from the
vcpkg-cache revision in
[`tools/slates/SharedPorts.json`](tools/slates/SharedPorts.json) and then runs vcpkg.

| SDK | Environment root |
| --- | --- |
| gView | `GCANVAS_SDK_ROOT` |
| SaltsBase | `SALTS_BASE_ROOT` |
| CMeta | `CMETA_ROOT` |
| SaltsUtils | `SALTS_UTILS_ROOT` |
| Toad | `TOAD_ROOT` |
