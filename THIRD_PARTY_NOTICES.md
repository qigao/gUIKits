# Third-Party Notices

gUIKits first-party code is licensed under the Apache License 2.0.
Bundled third-party components retain their upstream license terms.

| Component | Repository path | Upstream license | Notes |
| --- | --- | --- | --- |
| TinyFSM | `vendor/tinyfsm/` | MIT | License text is embedded in `vendor/tinyfsm/tinyfsm.hpp`. |
| miniblas / linalg | `vendor/miniblas/` | See upstream author (`Jan Zwiener`) | Bundled C linear algebra helpers; add upstream license text before binary redistribution. |
| DaisyUI themes & catalog | `gUIkits/assets/daisyui/` | MIT | See `gUIkits/assets/daisyui/LICENSE`. |
| Noto Sans CJK SC subsets | `gUIkits/examples/fonts/` | SIL OFL 1.1 | See `gUIkits/examples/fonts/OFL-Noto.txt`. |
| Lucide / Feather derived icons | `gUIkits/examples/telemoji/` | ISC / MIT | See `gUIkits/examples/telemoji/LUCIDE-LICENSE`. |
| unDraw SVG illustrations | `assets/undraw/` | unDraw License | See `assets/undraw/LICENSE`. |
| d3-shape curve adaptation | `charts/mermaid/flowchart/src/flowchart_curve.cpp` | ISC | Adapted from `d3-shape 3.2.0`; copyright notice embedded in source header. |
| Chart agent skills | `charts/skills/` | MIT | Adapted from `markdown-viewer/skills`; see `charts/skills/README.md`. |
| MIR | `tools/slates/SharedPorts.json` | MIT | Restored from the qigao/vcpkg-cache port. See `share/mir-jit/copyright` in the installed package. |
| SQLite Lemon parser generator | `tools/slates/Lemon.lock.json` | Public-domain dedication | The vcpkg-cache tool package includes the license and the matching SQLite parser template. |

Dependencies downloaded by vcpkg or another package manager are not relicensed
by gUIKits and remain governed by their respective upstream licenses.

The build restores gCanvas, GraphLayout, and Tango from the gView 0.0.16 Slate SDK. [Distribution notices](https://github.com/qigao/gView/blob/v0.0.16/THIRD_PARTY_NOTICES.md)
