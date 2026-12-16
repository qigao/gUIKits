# gUIKits

gUIKits is a native C/C++ UI and charting stack built around **gUIkits**, **gCanvas**,
and **Tango**. Current applications use XML, the existing CSS/Tailwind utility
catalog, and Toad controllers without requiring a browser runtime.

gUIkits supports typed Native Tailwind paint and gCanvas Shader/Material
replay in the desktop editor, including image tint, group opacity, and
Gaussian blur. The broader authoring and effect contracts are tracked in
[#17](https://github.com/qigao/gUIKits/issues/17) and
[#414](https://github.com/qigao/gUIKits/issues/414).

[ToadStudio](ToadStudio/README.md) is the visual UI designer. It combines a native widget canvas, the embedded NED editor and an interactive preview.

## Application authoring and ownership

- **XML** describes UI structure and static properties; gUIkits compiles it into an
  immutable `CompiledUiProgram` before instantiation.
- **Styles** use the existing CSS cascade and utility catalog, with a
  Native Tailwind path for typed paint utilities. Both feed the same Element
  tree and render pipeline.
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
| CSS/Tailwind | Catalog-based CSS utilities and Native Tailwind typed paint | Native layout, general style migration, and broader effect admission ([#17](https://github.com/qigao/gUIKits/issues/17)) |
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

## DaisyUI examples

The [DaisyUI gallery](gUIkits/examples/daisy_gallery/README.md) shows all 35 themes and 68 native component examples. The [Desktop Editor](gUIkits/examples/desktop_editor/editor.xml) and [XML/Toad chart integration test](gUIkits/tests/test_guikits_chart_toad.cpp) use the same opt-in `gUIkits_daisyui` Slate library.

```powershell
slate run --target guikits_daisy_gallery
slate run --target guikits_desktop_editor
```

## shadcn/ui example

The [shadcn/ui gallery](gUIkits/examples/shadcn_gallery/README.md) uses the
opt-in `gUIkits_shadcn` Slate library. It demonstrates light and dark themes,
form controls, navigation, and overlays in native XML.

```powershell
slate run --target shadcn_gallery
```

## Major modules

The [Chart Gallery](gUIkits/examples/chart_gallery/README.md) brings together
gChart, Infographic, Mermaid, and DotGraph previews with their source examples.

- `gUIkits/`: declarative UI, widgets, CSS, text, events, and application/controller runtime.
- `shared/`: graphics adapters, scene primitives, layout, and expression evaluation.
- gView provides gCanvas for native rendering and windows, GraphLayout for graph layout, and Tango for terminal UI. [gView repository](https://github.com/qigao/gView)
- `shared/markdown/`: the Stun forwarding adapter for SaltsBase's canonical C11
  Markdown parser, plus the UI/CMeta semantic projection.
- `charts/`: domain chart languages/renderers and reusable XML ChartFrame shells via `UiDocument` Fragment/Slot composition; plot/widgets remain native. See the [Mermaid documentation](charts/mermaid/README.md) and [chart composition design](gUIkits/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).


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
slate test --preset release-mingw --target guikits_desktop_editor_smoke_test
```

Use `slate test --preset release-mingw --list` to see the registered tests,
or add `--label charts`, `--label tango`, or `--label xml-runtime` to run
a suite. GPU tests use a display and a compatible OpenGL or Vulkan driver.

NED has its own Slate project and exports `ned_embed` for gUIkits hosts. To build the gUIkits SDK used by NED, install the controller and desktop host targets from this checkout.

```powershell
slate install --preset release-mingw --targets gUIkits_controller gUIkits_controller_toad gUIkits_gcanvas_window_host --components runtime,dev --prefix out/guikits-sdk/windows-x64
```

After installing `ned_embed` from the NED project, set `NED_EMBED_SDK_ROOT` in `.env` to its SDK prefix. Use the `release-mingw-ned-embed` preset for the Markdown, Toad Studio, and Tango examples that embed the editor.

```powershell
slate test --preset release-mingw-ned-embed --filter test_guikits_markdown_demo
```

`slate exec restore-lemon` installs the locked `Qigao.Lemon.Binary` package for
the build host. Supply a GitHub Packages read token through `GH_TOKEN` for the
download, or pass a cached package with `-- --archive path/to/package.nupkg`.
If you use a different host or install location, set `LEMON_ROOT` to the
payload root printed by the restore command.

Stage the editor, its document plugin, and runtime DLLs with
`slate install --preset release-mingw --target guikits_desktop_editor --components runtime --prefix build/editor`.

Export the gUIkits plugin host and native Tailwind SDKs with
`slate install --preset release-mingw --targets gUIkits_plugin_host gUIkits_tailwind_native --components runtime,dev --prefix build/guikits-sdk`.
Consumers import the installed `share/slate/<target>/pkg.json` files.

### Focused validation

- Run the chart adapter tests against the published GraphLayout SDK with
  `slate test --root .ci/graphlayout` after `slate exec restore-gcanvas`. The gView
  release matrix qualifies the GraphLayout algorithms.
- Tango's source and native tests live in gView. From that checkout, run
  `slate test --preset tango-mingw --label tango` on Windows or use the `tango`
  preset on Linux and macOS. gUIkits uses the installed Tango SDK for its examples
  and integration tests.
- Run the highlighter loader with `slate test --root gUIkits/tests/highlighter_loader_contract`.
- Linux CI uses `slate test --preset linux-asan --label xml-runtime` after
  restoring the Linux SDKs and vcpkg packages. The same preset supports the
  `flowchart`, `parser`, `animation`, `unicode`, and `measurement` labels.
  [Linux CI setup](.github/workflows/runtime-conformance.yml)

### SDK pins

`slate exec restore-gcanvas` installs the pinned desktop gView SDK with
gCanvas, GraphLayout, and Tango. Set `GCANVAS_SDK_ROOT` to the platform prefix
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
