# Stun

Stun is a native C/C++ UI and charting stack built around **FlexUI**, **Flex**,
and **gCanvas**. Current applications use XML, the existing CSS/Tailwind utility
catalog, and Toad controllers without requiring a browser runtime.

Native typed Tailwind and Slang Shader/Material integration are planned in
[#17](https://github.com/qigao/stun/issues/17) and
[#414](https://github.com/qigao/stun/issues/414). The current SDK migration
provides the Toad controller foundation; it does not implement those render
or authoring changes.

## Application authoring and ownership

- **XML** describes UI structure and static properties; FlexUI compiles it into an
  immutable `CompiledUiProgram` before instantiation.
- **CSS** currently owns the style cascade and animation declarations. The
  current utility catalog generates CSS into that same cascade. The planned
  Native Tailwind compiler will produce typed native properties directly.
- **Toad** controllers receive typed event snapshots and request bounded
  UI mutations and service commands. The architecture keeps Element pointers,
  renderer access, and GPU resources in the native host.
- **FlexUI** owns the Element tree, computed style, widgets, layout, and application
  candidate publication. A failed reload must leave the active instance intact.
- **Salts::Unicode** supplies strict UTF-8 scanning, versioned Unicode properties,
  and text boundaries. FlexUI owns typography and editing policy above them.
- **gCanvas** owns canvas/window/GPU drawing resources and consumes rendering
  commands; application semantics remain in FlexUI.

These ownership rules are the design contract. Current scope matters:

| Area | Current implementation | Remaining work |
| --- | --- | --- |
| Unicode/text | Strict scalar scanning, emoji property/presentation separation, grapheme-based approximate layout, and XML UTF-8 admission | Real shaping/measurement integration, editable grapheme geometry, complete application boundary coverage ([#15](https://github.com/qigao/stun/issues/15)) |
| XML | Registered content preflight, anonymous nodes, natural text, strict UTF-8 admission, and real headless load/reload regressions | Complete property/event/binding schemas, stable internal identity, precise decoded-text source maps, and ordered mixed content ([#16](https://github.com/qigao/stun/issues/16)) |
| CSS/Tailwind | Catalog-based utility compilation into the existing StyleEngine cascade | Native typed Tailwind compilation and backend effect contracts ([#17](https://github.com/qigao/stun/issues/17)) |
| Desktop delivery | Native application/controller code using the current Toad Host ABI v1 | SDK/runtime qualification ([#411](https://github.com/qigao/stun/issues/411)), supported installed distributions/platforms, and physical-GPU qualification ([#31](https://github.com/qigao/stun/issues/31)) |
| Programmable effects | Existing gCanvas drawing paths and backend shaders | Slang assets, shared Shader/Material parameters, and offscreen composition ([#414](https://github.com/qigao/stun/issues/414)) |

See the [architecture](flexUI/docs/ARCHITECTURE.md),
[XML/CSS/Toad decision](flexUI/docs/XML_CSS_TOAD_ARCHITECTURE.md),
[desktop design](flexUI/docs/FLEXUI_DESKTOP_DESIGN.md),
[controller design](flexUI/docs/TOAD_CONTROLLER_DESIGN.md), and
[current utility JIT design](flexUI/docs/TAILWIND_JIT_DEFAULT_DESIGN.md).
The application umbrella is [#1](https://github.com/qigao/stun/issues/1).

## Major modules

- `flexUI/`: declarative UI, widgets, CSS, text, events, and application/controller runtime.
- `flex/`: expression, animation, scene/runtime, and rendering capabilities. Native
  capabilities remain useful independently of the legacy `.flex` source DSL.
- `shared/gcanvas/`: native canvas/window/GPU substrate.
- `shared/layout/`: independently consumable graph layout algorithms.
- `shared/markdown/`: the Stun forwarding adapter for SaltsBase's canonical C11
  Markdown parser, plus the UI/CMeta semantic projection.
- `charts/`: domain chart languages/renderers and reusable XML ChartFrame shells via `UiDocument` Fragment/Slot composition; plot/widgets remain native. See the [Mermaid documentation](charts/mermaid/README.md) and [chart composition design](flexUI/docs/CHART_UI_DOCUMENT_COMPOSITION_DESIGN.md).
- `tango/`: terminal UI support.

The legacy `.flex` source path remains during migration. Its deletion requires
consumer and install-tree validation; it is separate from retaining native Flex
animation, numerical MIR, layout, and physics capabilities.

## Published native SDKs

The current dependency graph uses only these selected split SDK releases:

| SDK | Release | Environment root |
| --- | --- | --- |
| SaltsBase | [0.1.8](https://github.com/qigao/salts-base/releases/tag/v0.1.8) | `SALTS_BASE_ROOT` |
| CMeta | [0.1.7](https://github.com/qigao/cmeta/releases/tag/v0.1.7) | `CMETA_ROOT` |
| SaltsUtils | [0.1.4](https://github.com/qigao/salts-utils/releases/tag/v0.1.4) | `SALTS_UTILS_ROOT` |
| Toad | [0.1.3](https://github.com/qigao/ToadScript/releases/tag/v0.1.3) | `TOAD_ROOT` |

Toad is optional in the full build and enabled by `FLEXUI_ENABLE_TOAD=ON`.
It is required by the controller/editor build below. The adapter consumes
`find_package(Toad CONFIG REQUIRED)`, `Toad::Script`, and `<toad/script.h>`;
script assets use `.toad`.

The existing [SDK restore entry](.github/scripts/restore-flexui-tango-sdk.py)
downloads the published archives with curl and verifies their pinned SHA256
digests. Restore once into a fresh SDK destination, then reuse those roots
for subsequent builds. Packages stay in separate prefixes so their exported
dependency contracts remain authoritative. The old monolithic Salts SDK and
its release resolver/restore path are retired; no compatibility or fallback
package is supported.

Use Windows LLVM-MinGW or the host's Clang on Linux/macOS. Put the selected
`clang`, `clang++`, CMake, Ninja, Python 3.12+, and curl on `PATH`.
`VCPKG_ROOT` selects an existing vcpkg checkout at the manifest baseline
`b1b19307e2d2ec1eefbdb7ea069de7d4bcd31f01`; local presets use that checkout's
toolchain. No personal compiler or SDK paths are stored in the presets.

## Flex/FlexUI core development on Windows

`win-core-release-user` uses Ninja, LLVM-MinGW, and `x64-mingw-dynamic`
dependencies. It enables plugin support and disables bundled application
targets. `win-release-user` retains the full application configuration;
`win-dev-toad-user` selects a separate Debug build with Toad enabled.

Run from the repository root in PowerShell after selecting LLVM-MinGW on
`PATH` and setting `VCPKG_ROOT`:

```powershell
$stunSdk = Join-Path (Get-Location) 'build/sdk/windows-llvm-mingw-x64'
python .github/scripts/restore-flexui-tango-sdk.py `
  --sdk $stunSdk --archives build/sdk-archives `
  --profile windows-llvm-mingw-x64 --packages salts-base cmeta salts-utils toad
$env:SALTS_BASE_ROOT = Join-Path $stunSdk 'salts-base'
$env:CMETA_ROOT = Join-Path $stunSdk 'cmeta'
$env:SALTS_UTILS_ROOT = Join-Path $stunSdk 'salts-utils'
$env:TOAD_ROOT = Join-Path $stunSdk 'toad/windows-x64'

cmake --preset win-core-release-user -DFLEXUI_ENABLE_TOAD=ON
cmake --build --preset win-core-release-user --target test_toad_controller test_toad_application test_desktop_editor_controller --parallel 2
ctest --preset win-core-release-user -R '^(test_toad_controller|test_toad_application|test_desktop_editor_controller)$'
```

The Windows test presets include the selected SDK runtime directories on
`PATH`. The install preset is `install-win-core-release-user`, with destination
`build/llvm-mingw-core-release/install`.

## Existing Linux desktop editor build

The existing `.github/scripts/gui_runtime` entry builds the production
FlexUI controller, widgets, gCanvas renderer, and `flexui_desktop_editor`.
It also registers the existing native tests. The commands below use Clang,
the same four SDK releases, the existing XML dependency build, and re2c 4.5.1
on `PATH`. The desktop application needs the normal GLFW/OpenGL system
development libraries and a display session.

```bash
export CC=clang CXX=clang++
stun_sdk="$PWD/build/sdk/linux-clang-x64"
python3 .github/scripts/restore-flexui-tango-sdk.py \
  --sdk "$stun_sdk" --archives build/sdk-archives \
  --profile linux-clang-x64 --packages salts-base cmeta salts-utils toad
export SALTS_BASE_ROOT="$stun_sdk/salts-base"
export CMETA_ROOT="$stun_sdk/cmeta"
export SALTS_UTILS_ROOT="$stun_sdk/salts-utils"
export TOAD_ROOT="$stun_sdk/toad/linux-x64"
export LD_LIBRARY_PATH="$SALTS_BASE_ROOT/lib:$CMETA_ROOT/lib:$SALTS_UTILS_ROOT/lib:$TOAD_ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

"$VCPKG_ROOT/vcpkg" install --classic --triplet x64-linux \
  nlohmann-json pugixml freetype stb zlib glfw3 glad plutosvg vulkan-headers

stun_xml_sdk="$PWD/build/xml-sdk"
cmake -S flexUI/tests/xml-runtime-deps -B build/xml-deps -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-linux -DVCPKG_MANIFEST_MODE=OFF \
  -DCMAKE_INSTALL_PREFIX="$stun_xml_sdk"
cmake --build build/xml-deps --parallel 2
cmake --install build/xml-deps

cmake -S .github/scripts/gui_runtime -B build/stun-gui -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-linux -DVCPKG_MANIFEST_MODE=OFF \
  "-DCMAKE_PREFIX_PATH=$SALTS_BASE_ROOT;$CMETA_ROOT;$SALTS_UTILS_ROOT;$TOAD_ROOT;$stun_xml_sdk;$VCPKG_ROOT/installed/x64-linux" \
  -DSTB_INCLUDE_DIRS="$VCPKG_ROOT/installed/x64-linux/include"
cmake --build build/stun-gui --target flexui_desktop_editor \
  test_toad_controller test_toad_application test_desktop_editor_controller --parallel 2
ctest --test-dir build/stun-gui --output-on-failure --no-tests=error \
  -R '^(test_toad_controller|test_toad_application|test_desktop_editor_controller)$'
build/stun-gui/bin/flexui_desktop_editor
```

The full-project Linux presets are `linux-dev-user` and `linux-release-user`;
both select Clang. Runtime and platform evidence is recorded against the
actual source HEAD in [#411](https://github.com/qigao/stun/issues/411).
Native Tailwind, Slang, and offscreen effects continue under
[#414](https://github.com/qigao/stun/issues/414).

