# Stun native CI

## Acceptance rules

CI builds actual production targets and executes necessary behavior tests.
No empty executables, standalone type/compile probes, install/consume fixtures,
synthetic acceptance status, CI-policy self-tests, compiler-version probes or
cache-statistics pass gates. Delete superseded APIs, fallback code and redundant
test paths rather than preserving them for compatibility. Keep essential
external input/size/allocation/lifetime checks and propagate real errors.
Windows uses pinned LLVM-MinGW; Linux and macOS use native Clang. A real
sanitizer or concurrent ownership regression is not a redundant test merely
because the same code also runs without instrumentation.

## Active workflows

| Workflow | Real purpose |
| --- | --- |
| runtime-conformance.yml | Flowchart AST/JSON/curve and independent Mermaid semantic assertions, typed animation/transition, headless text measurements, XML/Binding/PluginHost/Tango behavior, Unicode, other Mermaid parsers and expression runtime; ASan/UBSan where configured |
| graphlayout-native.yml | Native graph algorithms and chart adapters; Linux Clang, Windows LLVM-MinGW, macOS Apple Clang |
| tango-core.yml | Actual native core and C++ owner bridge; one ASan/UBSan Linux build and a separate TSan mailbox target |
| markdown-highlighter-loader.yml | Native dynamic provider/loader lifetime and concurrent reload, plus Linux TSan |
| gcanvas-native-sdk.yml | Real desktop SDK producer and native regressions on four architecture profiles; Linux framebuffer pixels; only tested producer artifacts are packaged |
| gcanvas-gles-runtime.yml | Actual GLES shader/pixel regression |
| gcanvas-android-egl.yml | Actual ARM64 EGL host compile/link against NDK (not an empty executable); x86_64 runtime is covered separately |
| gcanvas-android-runtime.yml | Native lifecycle APK and real x86_64 emulator Surface replacement regression |
| publish-gcanvas-sdk.yml | Explicit publication of qualified producer assets, not installer/consumer testing |

The former separate Flowchart AST workflow is deleted; its actual AST
regression already runs in runtime conformance with the JSON/golden suite.
The independent Mermaid semantic test now runs in that same job, only when
Flowchart changes are applicable. The Android static-assert-only executable,
plugin-table initialization test, animation object-only target and three
headless XML object-only adapter probes are removed. The native plugin DSO,
actual parser/render/layout and input regressions remain. These removals do
not establish runtime coverage of the former compile-only adapters.

## Source selection and errors

Focused workflows use their actual GitHub path filters and check out the
event's immutable PR head (or push/dispatch commit). Runtime conformance
uses one small scheduling job, comparing the cumulative PR diff or exact
master push delta to select existing behavior suites. A missing history or
invalid required event input fails directly. Manual dispatch and ci/full
request full runtime qualification; unrelated labels do not cancel a real
qualification. The scope job itself is not test evidence. No separate
source-routing or exact-HEAD verification self-test is executed. Review real
executed test/build jobs on the precise candidate before merge; skipped jobs
are not passes. The existing master PR and non-fast-forward/deletion
protections remain; server-side ruleset 26090409 has no synthetic required
status check.

## Dependency and delivery boundary

Use published split SaltsBase/CMeta/SaltsUtils and shared vcpkg infrastructure.
Install third-party dependencies only as needed by actual builds. Do not
generate temporary installed consumers or package probes. The gCanvas SDK
installation/archive is the actual producer delivery, not a consumer test.
Preserve versioned dependency digests, package identity and the tested
source tree in the publication gate. See CCACHE.md for cache use.

Former GUI screenshot/Tango demo/headless workflow helpers retained for
manual real diagnostics are not active CI. They are not substitutes for
actual GUI or native runtime evidence. Earlier policy and historical evidence
are available in Git history, not current acceptance rules.

The native XML runtime now shares its real gCanvas renderer and WindowHost
build with the former independent measurement regression. Actual hidden
OpenGL application lifecycle and renderer tests run in the existing Linux
Runtime job using system Mesa/Xvfb. This replaces duplicate measurement
compilation; no GUI screenshot workflow or compile-only test is added.
