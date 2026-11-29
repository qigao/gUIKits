# Native gCanvas SDK producer: desktop OpenGL

This is a normal producer build of the actual gCanvas targets, not a downstream installer/consumer test. It isolates the SDK manifest from the full Stun application dependency graph.

The initial profile builds and exports `gCanvas::Core`, `gCanvas::OpenGL`, and `gCanvas::Window` as static C++ libraries. Windows x64 uses LLVM-MinGW 20261020 and the canonical Qigao Windows dependency triplet. Linux x64 uses host Clang and x64-linux. The workflow uses the pinned vcpkg-cache toolchain and a reviewed vcpkg baseline. The package does not contain a second copy of third-party libraries; downstream builds must select one ABI-compatible dependency graph.

The producer runs all configured existing gCanvas regressions. Linux additionally runs the existing real OpenGL framebuffer pixel test under X11/Xvfb with Mesa. Windows hosted CI qualifies compilation/linking and native non-GPU regressions, not native GPU pixel parity. This distinction must be preserved when releasing the package.

Only after a successful build and CTest run does the workflow execute the producer's existing CMake install rules and package the installed headers, libraries, exported CMake targets, license, source/dependency/compiler provenance, and SHA256SUMS. Workflow artifacts are release candidates; no release is automatically published. A downstream lock must record the published archive URL, SHA256, exact producer source, profile, and compatible dependencies. FreeType 2.13.3 is selected to match the current ClearTTY public API version; ClearTTY's private allocator overlay is not silently replaced and its actual combined dependency closure remains a downstream acceptance gate.

The first profile intentionally does not enable Vulkan, GLES, AndroidEGL, SVG, ShaderRuntime, Slang, or FlexUI. Those capabilities require separately qualified producer profiles. The gCanvas host and GPU resource lifetime remain the shared implementation's responsibility. This package does not prove TerminalCanvas integration, font-atlas retirement, or the ClearTTY framebuffer and child I/O gate (qigao/clearTTY#19).

Use the `gCanvas native SDK` workflow manually for a selected source revision, or the normal producer PR/push triggers when the SDK build/export contract changes. No MSVC, Mono, installer/consumer fixture, compiler probe, or backend fallback is introduced.

## Publish an immutable SDK release

After the producer PR has all seven native workflows green and is merged to master, run **Publish gCanvas native SDK** on master from the Actions tab. Enter the exact tested PR HEAD, its successful native SDK run ID, and the producer version (initially 0.8.0). The selected source tree must be identical to the master tree at dispatch; a squash merge with the same tree is valid. A subsequent source change requires a newly qualified producer instead of silently publishing stale binaries.

The workflow downloads the two tested archives from that exact run, verifies SHA256 and embedded producer identity, then creates a versioned draft release and publishes it only after all assets have been uploaded. The tag is `gcanvas-v<version>`; existing tags are rejected. The combined release manifest records both source and release commits, the workflow run IDs, architecture/ABI provenance and hashes. The consumer must pin the versioned release URL and exact archive SHA256, not a moving branch, tag alias, or temporary Actions artifact.

No publication is triggered by ordinary PR or push CI. A failed publication that leaves a draft requires an explicit maintainer decision; the workflow does not overwrite an existing tag or automatically replace assets.
