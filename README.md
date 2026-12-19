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
  `DesktopApplicationBuilder::native_styles` or `Box::load_native_styles`.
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
[XML/CSS/Toad decision](gUIkits/docs/XML_CSS_TOAD_ARCHITECTURE.md),
[desktop design](gUIkits/docs/GUIKITS_DESKTOP_DESIGN.md),
[controller design](gUIkits/docs/TOAD_CONTROLLER_DESIGN.md), and
[current utility JIT design](gUIkits/docs/TAILWIND_JIT_DEFAULT_DESIGN.md).
The migration proposals cover [Native Tailwind and backend effects](gUIkits/docs/TAILWIND_NATIVE_BACKENDS_DESIGN.md)
and the [XML component module schema](gUIkits/docs/XML_COMPONENT_MODULE_SCHEMA_DESIGN.md).
The application umbrella is [#1](https://github.com/qigao/gUIKits/issues/1).

## Major modules

- `gUIkits/`: declarative UI, widgets, native styles, text, events, and application/controller runtime.
- `shared/`: graphics adapters, scene primitives, layout, and expression evaluation.
- gView provides gCanvas for native rendering and windows, gLayout for graph layout, and Tango for terminal UI. [gView repository](https://github.com/qigao/gView)
- `shared/markdown/`: the gUIkits forwarding adapter for SaltsBase's canonical C11
  Markdown parser, plus the UI/CMeta semantic projection.
- `charts/`: domain chart languages/renderers and reusable XML ChartFrame shells via `UiDocument` Fragment/Slot composition; plot/widgets remain native. See the [Mermaid documentation](charts/mermaid/README.md) and [chart composition design](gUIkits/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).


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

slate doctor --preset release-mingw
slate build --preset release-mingw
slate test --preset release-mingw
```

Use `slate test --preset release-mingw --list` to see the registered tests,
or add `--label charts`, `--label tango`, or `--label xml-runtime` to run
a suite. GPU tests use a display and a compatible Vulkan driver.

### Desktop SDK

Restore the [gView v0.0.18 SDK](https://github.com/qigao/gView/releases/tag/v0.0.18)
with `slate exec restore-gcanvas`. On Windows, set `GCANVAS_SDK_ROOT` to
`build/dependencies/gcanvas-sdk-0.0.18/windows-x64`. Update any existing
local override when upgrading.

The prebuilt SDK uses Vulkan for rendering and GLFW for windowing, input
and surface creation. The SDK checker rejects Windows builds carrying an
OpenGL backend or GLAD.

Use the `desktop-sdk` preset for distribution. It omits text stylesheet loading
and CSS emission. The in-tree regression build also compiles the text reader
under `gUIkits/tests/fixtures` to exercise historical rendering fixtures.
Install into a fresh prefix when moving from a previous SDK. The three
public shared libraries have matching `share/slate/<target>/pkg.json` files.
Link the targets used by your application and deploy their runtime dependencies.

```powershell
slate install --preset desktop-sdk --targets gUIkits gCharts markdown --components runtime,dev --prefix out/desktop-sdk/windows-x64
python tools/slate/check_shared_sdk.py out/desktop-sdk/windows-x64
```

| Target | Provides |
| --- | --- |
| `gUIkits` | Widgets, styling, controllers, services, Toad bindings and desktop window host |
| `gCharts` | Charts, Infographic, Mermaid and DOT, including the existing `gChart` C++ API |
| `markdown` | Native Markdown preview with local images and on-demand charts |

Link the `gCharts` target and include the specific headers you use, such as
`<gChart/gChart.h>` for the chart API or `<gChart/markdown_chart.h>` for
the Markdown factories in `gChart::api`.

Internal static libraries stay in the build directory. Windows development
files include MinGW import libraries (`*.dll.a`). DaisyUI and shadcn ship as native
preset data under `share/gUIkits`. Lucid embeds these assets in ToadStudio.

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
- Run the highlighter loader with `slate test --root gUIkits/tests/highlighter_loader_contract`.
- Linux CI uses `slate test --preset linux-asan --label xml-runtime` after
  restoring the Linux SDKs and vcpkg packages. The same preset supports the
  `flowchart`, `parser`, `animation`, `unicode`, and `measurement` labels.
  [Linux CI setup](.github/workflows/runtime-conformance.yml)

### SDK pins

`slate exec restore-gcanvas` installs the pinned desktop gView SDK with
gCanvas, gLayout, and Tango. Set `GCANVAS_SDK_ROOT` to the platform prefix
printed by the restore command. Use the matching SaltsBase and CMeta SDKs
pinned in [`tools/slates/SDKReleases.json`](tools/slates/SDKReleases.json).

The root `vcpkg.json` pins the remaining native packages.
`slate exec restore-dependencies` stages the MIR
and Tree-sitter CLI overlays from the vcpkg-cache revision in
[`tools/slates/SharedPorts.json`](tools/slates/SharedPorts.json) and then runs vcpkg.

| SDK | Environment root |
| --- | --- |
| gView | `GCANVAS_SDK_ROOT` |
| SaltsBase | `SALTS_BASE_ROOT` |
| CMeta | `CMETA_ROOT` |
| SaltsUtils | `SALTS_UTILS_ROOT` |
| Toad | `TOAD_ROOT` |
