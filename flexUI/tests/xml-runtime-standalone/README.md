# Native XML and desktop runtime qualification

This profile builds the normal production `flexUI`, `flexUI_controller`, Flex
Runtime/Compiler/Expression/Render/Animation and Markdown targets.
The existing Linux Runtime CI additionally enables STUN_RUNTIME_DESKTOP:
it builds the real gCanvas Core/Svg/OpenGL/Window and Flex renderer,
then executes the existing desktop application lifecycle and renderer suites
under system Mesa/Xvfb. There is one production graph, not a second gCanvas
build for text measurement or an installed-consumer project.
It executes the original XML admission, XML compiler, UI document, widget registry,
content model and desktop application suites with ASan/UBSan. Whole-tree schema
rejection, factory ordering, failed application publication and failed reload
preservation run against the actual implementation.

The only extra include roots compensate for existing repository-root-relative
paths in the production CMake modules. No source substitutes, missing-symbol
stubs, section garbage collection or sanitizer exclusions are used.

Install the published SaltsBase, CMeta and SaltsUtils SDKs used by runtime-conformance CI,
plus re2c, nlohmann-json, FreeType, stb and pugixml. Build the three small upstream
source dependencies into a separate prefix:

```sh
cmake -S flexUI/tests/xml-runtime-deps -B build/xml-deps \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/xml-deps-install"
cmake --build build/xml-deps --parallel 2
cmake --install build/xml-deps
cmake -S flexUI/tests/xml-runtime-standalone -B build/xml-runtime \
  -DCMAKE_BUILD_TYPE=Debug \
  "-DCMAKE_PREFIX_PATH=$SALTS_BASE_ROOT;$CMETA_ROOT;$SALTS_UTILS_ROOT;$PWD/build/xml-deps-install" \
  -DSTB_INCLUDE_DIRS=/usr/include/stb
cmake --build build/xml-runtime --target stun_xml_runtime_qualification --parallel 2
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build/xml-runtime --no-tests=error --verbose --output-on-failure
```

The dependency profile checks the exact commits behind Lexbor 3.0.0, Box2D 3.1.1
and tree-sitter 0.25.10. Its tree-sitter package exports the real upstream library
under the package spelling consumed by FlexUI. CI caches only these installed
third-party dependencies; first-party production targets are rebuilt with
sanitizers for each applicable head.

## Native Toad acceptance

`FLEXUI_ENABLE_TOAD` defaults to `OFF`, preserving the sanitizer profile above.
Enable it with the published Toad SDK and its matching SaltsBase, CMeta and
SaltsUtils SDKs to build the real `FlexUI::ControllerToad` adapter and register
three existing suites in the same `stun_xml_runtime_qualification` aggregate:

- `test_toad_controller`: interpreter/JIT lifecycle, typed values, limits and
  owner-thread checks, including cached export resolution.
- `test_toad_application`: XML/CSS/Toad application composition and UI mutation.
- `test_desktop_editor_controller`: the actual
  `flexUI/examples/desktop_editor/editor.toad` source and service-completion behavior.

After installing the dependencies described above, a native build can run these
suites without sanitizer instrumentation:

```sh
cmake -S flexUI/tests/xml-runtime-standalone -B build/xml-runtime-toad \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DENABLE_SANITIZER_ADDRESS=OFF -DENABLE_SANITIZER_UNDEFINED=OFF \
  -DFLEXUI_ENABLE_TOAD=ON -DTOAD_ROOT="$TOAD_ROOT" \
  "-DCMAKE_PREFIX_PATH=$SALTS_BASE_ROOT;$CMETA_ROOT;$SALTS_UTILS_ROOT;$TOAD_ROOT;$PWD/build/xml-deps-install" \
  -DSTB_INCLUDE_DIRS=/usr/include/stb
cmake --build build/xml-runtime-toad --target \
  test_toad_controller test_toad_application test_desktop_editor_controller --parallel 2
ctest --test-dir build/xml-runtime-toad --no-tests=error --output-on-failure \
  -R '^(test_toad_controller|test_toad_application|test_desktop_editor_controller)$'
```

Use the SDK package for the native host. Windows uses LLVM-MinGW and the SDK
runtime directories on `PATH`; POSIX hosts need their SDK shared libraries on
the loader path. Configure these native dependencies and runtime paths when
running the standalone profile locally. The separate Windows/macOS FlexUI
headless and desktop screenshot workflows were retired; native Runtime
Conformance remains the automated integration gate.
All three tests retain a 120-second CTest timeout.

The optional local headless profile excludes the native window. CI enables
STUN_RUNTIME_DESKTOP=ON with GLFW, GLAD (GL 4.3 + extensions), the exact
qualified PlutoSVG/PlutoVG source dependencies, and the system X11/Mesa/Xvfb
environment. Its actual WindowHost test uses hidden OpenGL windows, service
completion, owner thread and shutdown behavior. Vulkan is only tested when
its real backend is selected in the ordinary full build; it is not silently
substituted. No screenshot workflow, generated consumer or separate compile
probe is restored. Linux software rendering does not establish physical GPU
or Windows IMM end-to-end parity. This profile does not qualify an installed
editor (#31). The native PluginHost, real dynamically loaded plugin fixtures and
completion lifecycle tests are included. With Toad disabled, existing
ScriptModuleFactory fixtures cover the controller/application boundary without
qualifying a published Toad runtime.

Content-model checks cover registered tags, children and declared text;
complete property/event/binding schemas and stable internal reconciliation identity
remain separate #16 work. Natural text concatenates character data/CDATA,
trims only outer XML formatting whitespace, and preserves internal whitespace.
Mixed text with element children is explicitly rejected. Text diagnostics anchor
the first contributing XML text node; their zero length does not claim an exact
raw range across entity/CDATA decoding and trimming. Anonymous nodes stay outside
the named index; event and binding targets require an explicit id. The no-registry
instantiation overload remains an explicit structural compatibility path.
