# Third-Party Notices

Stun first-party code is licensed under the Apache License 2.0.
Bundled third-party components retain their upstream license terms.

| Component | Repository path | Upstream license | Notes |
| --- | --- | --- | --- |
| TextEdit | `TextEdit/` | MIT | See `TextEdit/LICENSE`. |
| OpenXLSX | `vcpkg.json` | BSD-3-Clause | See `share/openxlsx/copyright` in the installed package. |
| MIR | `slates/SharedPorts.json` | MIT | Restored from the qigao/vcpkg-cache port. See `share/mir-jit/copyright` in the installed package. |
| NanoVG | `vendor/nanovg/nanovg/` | zlib | License notice is embedded in the upstream source. |
| NanoVG Metal backend | `vendor/nanovg/metal/` | MIT | See `vendor/nanovg/metal/LICENSE`. |
| Native File Dialog | `vendor/nfd/` | zlib | See `vendor/nfd/LICENSE`. |
| TinyFSM | `vendor/tinyfsm/` | MIT | License text is embedded in `vendor/tinyfsm/tinyfsm.hpp`. |
| SQLite Lemon parser generator | `slates/Lemon.lock.json` | Public-domain dedication | The vcpkg-cache tool package includes the license and the matching SQLite parser template. |

Dependencies downloaded by vcpkg or another package manager are not relicensed
by Stun and remain governed by their respective upstream licenses.

## Optional offline shader compiler

These host-build dependencies are used only when `GCANVAS_BUILD_SHADER_COMPILER`
is enabled. They are not linked into gCanvas's canvas backends or Android runtime.

| Component | Pinned source | Upstream license | Use |
| --- | --- | --- | --- |
| Slang | [v2026.23](https://github.com/shader-slang/slang/releases/tag/v2026.23) | Apache-2.0 with LLVM exception; the downloaded bundle retains its upstream and third-party notices. | Native `slangc` subprocess; archive and runtime-file SHA256 values are recorded in the toolchain lock. |
| SPIRV-Cross | [vcpkg 1.4.309.0](https://github.com/microsoft/vcpkg/blob/b1b19307e2d2ec1eefbdb7ea069de7d4bcd31f01/ports/spirv-cross/vcpkg.json) | Apache-2.0 | SPIR-V reflection and GLSL/ESSL generation. |
| SPIRV-Tools | [vcpkg 1.4.309.0](https://github.com/microsoft/vcpkg/blob/b1b19307e2d2ec1eefbdb7ea069de7d4bcd31f01/ports/spirv-tools/vcpkg.json) | Apache-2.0 | Native SPIR-V validation. |
| PicoSHA2 | [vcpkg 1.0.1](https://github.com/microsoft/vcpkg/blob/b1b19307e2d2ec1eefbdb7ea069de7d4bcd31f01/ports/picosha2/vcpkg.json) | MIT | Compiler-only SHA256 content and toolchain identities. |

The build restores gCanvas and GraphLayout 0.0.4 from their published Slate SDK. [Distribution notices](https://github.com/qigao/gCanvas/blob/v0.0.4/THIRD_PARTY_NOTICES.md)
