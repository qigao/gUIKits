# Stun

Stun is a native C/C++ UI and charting stack built around **FlexUI**, **gCanvas**,
and **Tango**. Current applications use XML, the existing CSS/Tailwind utility
catalog, and Toad controllers without requiring a browser runtime.

FlexUI supports typed Native Tailwind paint and gCanvas Shader/Material
replay in the desktop editor, including image tint, group opacity, and
Gaussian blur. The broader authoring and effect contracts are tracked in
[#17](https://github.com/qigao/stun/issues/17) and
[#414](https://github.com/qigao/stun/issues/414).

## Application authoring and ownership

- **XML** describes UI structure and static properties; FlexUI compiles it into an
  immutable `CompiledUiProgram` before instantiation.
- **Styles** use the existing CSS cascade and utility catalog, with a
  Native Tailwind path for typed paint utilities. Both feed the same Element
  tree and render pipeline.
- **Toad** controllers receive typed event snapshots and request bounded
  UI mutations and service commands. The architecture keeps Element pointers,
  renderer access, and GPU resources in the native host.
- **FlexUI** owns the Element tree, computed style, widgets, layout, and application
  candidate publication. A failed reload must leave the active instance intact.
  Its Flexbox calculation lives in the shared `stun_layout` target, and its CSS
  Grid implementation lives in FlexUI.
- **Salts::Unicode** supplies strict UTF-8 scanning, versioned Unicode properties,
  and text boundaries. FlexUI owns typography and editing policy above them.
- **gCanvas** owns canvas/window/GPU drawing resources and consumes rendering
  commands; application semantics remain in FlexUI.
- **Tango** provides the terminal renderer for the optional `flexUI_tango` target.
  The application owns its terminal and input loop. For headless rendering,
  it can supply a Tango cell buffer instead.

The current implementation and remaining work follow these ownership rules.

| Area | Current implementation | Remaining work |
| --- | --- | --- |
| Unicode/text | Strict scalar scanning, emoji property/presentation separation, grapheme-based approximate layout, and XML UTF-8 admission | Real shaping/measurement integration, editable grapheme geometry, complete application boundary coverage ([#15](https://github.com/qigao/stun/issues/15)) |
| XML | Registered content preflight, anonymous nodes, natural text, strict UTF-8 admission, and real headless load/reload regressions | Complete property/event/binding schemas, stable internal identity, precise decoded-text source maps, and ordered mixed content ([#16](https://github.com/qigao/stun/issues/16)) |
| CSS/Tailwind | Catalog-based CSS utilities and Native Tailwind typed paint | Native layout, general style migration, and broader effect admission ([#17](https://github.com/qigao/stun/issues/17)) |
| Desktop delivery | Native application/controller code using the current Toad Host ABI v1 | SDK/runtime qualification ([#411](https://github.com/qigao/stun/issues/411)), supported installed distributions/platforms, and physical-GPU qualification ([#31](https://github.com/qigao/stun/issues/31)) |
| Programmable effects | Released gCanvas shader assets, Shader/Material image tint, and isolated Gaussian layers | Broader backend effect coverage and resource contracts ([#414](https://github.com/qigao/stun/issues/414)) |

See the [architecture](flexUI/docs/ARCHITECTURE.md),
[XML/CSS/Toad decision](flexUI/docs/XML_CSS_TOAD_ARCHITECTURE.md),
[desktop design](flexUI/docs/FLEXUI_DESKTOP_DESIGN.md),
[controller design](flexUI/docs/TOAD_CONTROLLER_DESIGN.md), and
[current utility JIT design](flexUI/docs/TAILWIND_JIT_DEFAULT_DESIGN.md).
The migration proposals cover [Native Tailwind and backend effects](flexUI/docs/TAILWIND_NATIVE_BACKENDS_DESIGN.md)
and the [XML component module schema](flexUI/docs/XML_COMPONENT_MODULE_SCHEMA_DESIGN.md).
The application umbrella is [#1](https://github.com/qigao/stun/issues/1).

## DaisyUI examples

The [DaisyUI gallery](flexUI/examples/daisy_gallery/README.md) shows all 35 themes and 68 native component examples. The [Desktop Editor](flexUI/examples/desktop_editor/editor.xml) and [XML/Toad chart demo](flexUI/examples/desktop_xml_toad_demo.cpp) use the same opt-in `flexUI_daisyui` Slate library in existing applications.

```powershell
slate run --target flexui_daisy_gallery
slate run --target flexui_desktop_editor
```

## Major modules

- `flexUI/`: declarative UI, widgets, CSS, text, events, and application/controller runtime.
- `shared/`: graphics adapters, scene primitives, layout, and expression evaluation.
- gCanvas and GraphLayout provide native canvas, window, and graph layout libraries. [Standalone repository](https://github.com/qigao/gCanvas)
- `shared/markdown/`: the Stun forwarding adapter for SaltsBase's canonical C11
  Markdown parser, plus the UI/CMeta semantic projection.
- `charts/`: domain chart languages/renderers and reusable XML ChartFrame shells via `UiDocument` Fragment/Slot composition; plot/widgets remain native. See the [Mermaid documentation](charts/mermaid/README.md) and [chart composition design](flexUI/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).
- `tango/`: terminal UI support.


## Build with Slate

The native build uses Slate, Ninja, and one vcpkg installation per compiler
ABI. `slate.json` imports `share/slate/<target>/pkg.json` directly from gCanvas,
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
slate run --preset release-mingw --target flexui_desktop_editor -- --smoke
```

Use `slate test --preset release-mingw --list` to see the registered tests,
or add `--label charts`, `--label tango`, or `--label xml-runtime` to run
a suite. GPU tests use a display and a compatible OpenGL or Vulkan driver.

The default native Slate build includes NED's FlexUI workbench and its pinned LSP SDK.
Use `ned` for the standalone application or link `ned_embed` to mount the editor in a FlexUI host.
The [NED build guide](ned/README.md) covers both uses.

`slate exec restore-lemon` installs the locked `Qigao.Lemon.Binary` package for
the build host. Supply a GitHub Packages read token through `GH_TOKEN` for the
download, or pass a cached package with `-- --archive path/to/package.nupkg`.
If you use a different host or install location, set `LEMON_ROOT` to the
payload root printed by the restore command.

Stage the editor, its document plugin, and runtime DLLs with
`slate install --preset release-mingw --target flexui_desktop_editor --components runtime --prefix build/editor`.

Export the FlexUI plugin host and native Tailwind SDKs with
`slate install --preset release-mingw --targets flexUI_plugin_host flexUI_tailwind_native --components runtime,dev --prefix build/flexui-sdk`.
Consumers import the installed `share/slate/<target>/pkg.json` files.

### Focused validation

- Run the chart adapter tests against the published GraphLayout SDK with
  `slate test --root .ci/graphlayout` after `slate exec restore-gcanvas`. The gCanvas
  release matrix qualifies the GraphLayout algorithms.
- For standalone Tango, restore SaltsBase with
  `slate exec restore-sdks -- --sdk build/sdk/tango --profile windows-llvm-mingw-x64 --sdk-set tango`.
  Use the corresponding `linux-clang-x64` or `macos-clang-arm64` profile on those hosts.
  Point `SALTS_BASE_ROOT` at the restored `build/sdk/tango/salts-base` prefix,
  then run `slate test --root .ci/tango`. The entry point imports the installed
  `salts/pkg.json` and `unicode/pkg.json`.
- Run the highlighter loader with `slate test --root flexUI/tests/highlighter_loader_contract`.
- Linux CI uses `slate test --preset linux-asan --label xml-runtime` after
  restoring the Linux SDKs and vcpkg packages. The same preset supports the
  `flowchart`, `parser`, `animation`, `unicode`, and `measurement` labels.
  [Linux CI setup](.github/workflows/runtime-conformance.yml)

### SDK pins

The main build requires SaltsBase's `markdown_html` and Toad's `toad_script`
package exports, plus a gCanvas shader SDK that references the upstream
`cmeta_cmeta` and `salts` packages. Until a matching release set is published,
point the SDK roots at installations built from the upstream export changes.
Standalone Tango uses the published SaltsBase 0.1.17 pin in
[`slates/SDKReleases.json`](slates/SDKReleases.json).

The root `vcpkg.json` pins the remaining native packages.
`slate exec restore-dependencies` stages the MIR
and Tree-sitter CLI overlays from the vcpkg-cache revision in
[`slates/SharedPorts.json`](slates/SharedPorts.json) and then runs vcpkg.
The C grammar is pinned to 0.24.1 for the shared Tree-sitter CLI 0.25.3.

| SDK | Environment root |
| --- | --- |
| gCanvas | `GCANVAS_SDK_ROOT` |
| SaltsBase | `SALTS_BASE_ROOT` |
| CMeta | `CMETA_ROOT` |
| SaltsUtils | `SALTS_UTILS_ROOT` |
| Toad | `TOAD_ROOT` |
