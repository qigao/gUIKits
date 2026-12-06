# Stun

Stun is a native C/C++ UI and charting stack built around **FlexUI**, **Flex**,
and **gCanvas**. Current applications use XML, the existing CSS/Tailwind utility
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
- **Salts::Unicode** supplies strict UTF-8 scanning, versioned Unicode properties,
  and text boundaries. FlexUI owns typography and editing policy above them.
- **gCanvas** owns canvas/window/GPU drawing resources and consumes rendering
  commands; application semantics remain in FlexUI.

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

## Major modules

- `flexUI/`: declarative UI, widgets, CSS, text, events, and application/controller runtime.
- `flex/`: expression, animation, scene/runtime, and rendering capabilities. Native
  capabilities remain useful independently of the legacy `.flex` source DSL.
- gCanvas and GraphLayout provide native canvas, window, and graph layout libraries. [Standalone repository](https://github.com/qigao/gCanvas)
- `shared/markdown/`: the Stun forwarding adapter for SaltsBase's canonical C11
  Markdown parser, plus the UI/CMeta semantic projection.
- `charts/`: domain chart languages/renderers and reusable XML ChartFrame shells via `UiDocument` Fragment/Slot composition; plot/widgets remain native. See the [Mermaid documentation](charts/mermaid/README.md) and [chart composition design](flexUI/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).
- `tango/`: terminal UI support.

The legacy `.flex` source path remains during migration. Its deletion requires
consumer and install-tree validation; it is separate from retaining native Flex
animation, numerical MIR, layout, and physics capabilities.

## Build with Slate

The native build uses Slate, Ninja, and one vcpkg installation per compiler
ABI. `slate exec restore-gcanvas` verifies and extracts the published gCanvas
and GraphLayout SDK for the native platform. Slate imports its
`share/slate/<target>/pkg.json` files. [gCanvas 0.0.4](https://github.com/qigao/gCanvas/releases/tag/v0.0.4)

### Windows x64

Put Slate, Ninja, re2c, pkgconf, Python 3.12+, Git, and curl on `PATH`.
Use Qigao LLVM-MinGW and the `qigao-x64-windows-llvm-mingw` overlay
triplet from vcpkg-cache v0.1.9. Set the compiler and vcpkg paths, and copy
`.env.example` to `.env` for the default SDK and dependency directories.
[LLVM-MinGW and vcpkg triplets](https://github.com/qigao/vcpkg-cache/tree/v0.1.9)

```powershell
if (!(Test-Path -LiteralPath .env)) { Copy-Item .env.example .env }
$env:LLVM_MINGW_ROOT = 'C:/tools/llvm-mingw'
$env:VCPKG_ROOT = 'C:/tools/vcpkg'
$env:LLVM_MINGW_HOST_DEPENDENCY_TOOLCHAIN_FILE = "$env:LLVM_MINGW_ROOT/qigao-host-toolchain.cmake"
$env:LLVM_MINGW_DEPENDENCY_TOOLCHAIN_FILE = "$env:LLVM_MINGW_ROOT/qigao-toolchain.cmake"
$env:QIGAO_PKGCONF_VERSION = pkgconf --version
$env:PATH = "$env:LLVM_MINGW_ROOT/bin;$env:PATH"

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

Stage the editor, its document plugin, and runtime DLLs with
`slate install --preset release-mingw --target flexui_desktop_editor --components runtime --prefix build/editor`.

Export the FlexUI plugin host and native Tailwind SDKs with
`slate install --preset release-mingw --targets flexUI_plugin_host flexUI_tailwind_native --components runtime,dev --prefix build/flexui-sdk`.
Consumers import the installed `share/slate/<target>/pkg.json` files.

### Focused validation

- Run the chart adapter tests against the published GraphLayout SDK with
  `slate test --root .ci/graphlayout` after restoring gCanvas. The gCanvas
  release matrix qualifies the GraphLayout algorithms.
- Run Tango with `slate test --root .ci/tango` after setting `SALTS_BASE_ROOT`
  to the platform SDK prefix.
- Run the highlighter loader with `slate test --root flexUI/tests/highlighter_loader_contract`.
- Linux CI uses `slate test --preset linux-asan --label xml-runtime` after
  restoring the Linux SDKs and vcpkg packages. The same preset supports the
  `flowchart`, `parser`, `animation`, `unicode`, and `measurement` labels.
  [Linux CI setup](.github/workflows/runtime-conformance.yml)

### SDK pins

The SDK restore commands verify the published archive digests and keep each
SDK in a separate prefix. The gCanvas archive supplies its own renderer
dependencies. The root `vcpkg.json` pins the remaining Stun dependencies.

| SDK | Version | Environment root |
| --- | --- | --- |
| SaltsBase | 0.1.8 | `SALTS_BASE_ROOT` |
| CMeta | 0.1.7 | `CMETA_ROOT` |
| SaltsUtils | 0.1.4 | `SALTS_UTILS_ROOT` |
| Toad | 0.1.3 | `TOAD_ROOT` |
