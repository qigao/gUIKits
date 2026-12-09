# NED

NED is a native code editor built on FlexUI and gCanvas. It opens files in tabs, browses and filters the current folder, and finds text in the active document. The editor includes Tree-sitter syntax highlighting, multiple carets, undo and redo, autosave, and explicit save. Files over 1 MiB open as read-only previews.

This workbench replaces the Dear ImGui application and embed interface. The terminal, LSP actions, Git gutter, docking, CRT effects, theme settings, and persistent undo belong to the earlier workbench. The source for that interface is kept for reference.

The root vcpkg registry supplies `nlohmann-json` for editor undo. The retained frontend source uses the registry's `stb` headers and NanoSVG parser and rasterizer libraries.

The retained Git and folder-dialog code uses `libgit2` and `nativefiledialog-extended` from the same registry.

## Standalone editor

Set up the repository's [Slate build and vcpkg dependencies](../README.md#build-with-slate), then run these commands from the repository root on Windows.

```powershell
slate build --preset release-mingw --targets ned ned_embed
slate test --preset release-mingw --label ned
slate run --preset release-mingw --target ned -- path/to/file
slate install --preset release-mingw --target ned --components runtime --prefix build/ned-runtime
```

On Linux and macOS, use the repository's `release` preset with the corresponding native SDKs. The optional argument to NED is a file or folder. With no argument, NED browses the working directory.

Each active NED unit test file has its own TinyTest target. This command selects the save-service target and runs one case with TAP output.

```powershell
slate test --preset release-mingw --filter ned_save_service_test -- --filter "EditorSave dirty path writes file and clears dirty" --tap
```

The root vcpkg manifest installs Tree-sitter and the pinned NED grammar overlay. Slate installs the workbench XML and CSS and the editor font in `bin/ned_assets` next to the executable. Keep that directory alongside NED.

## Keyboard shortcuts

Use Cmd on macOS and Ctrl on other platforms.

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Focus the path field |
| Ctrl+P | Focus the folder filter |
| Ctrl+F | Focus in-document find |
| Ctrl+S | Save the active document |
| Ctrl+W | Close the active tab |
| Alt+Up or Alt+Down | Add a caret |
| Ctrl+Z or Ctrl+Shift+Z | Undo or redo |
| Esc | Clear the selection or return focus to the path field |

## Embed in FlexUI

Link the Slate target `ned_embed` and include `ned_embed.h`. Register the editor with `ned::register_editor_widget(registry)` before building the host's FlexUI tree. Place it in the host's layout and give it an accessible name and a visible focus style.

```xml
<ned-editor id="source" aria-label="Source editor" focusable="true"/>
```

Get the mounted component with `box.get_by_id("source")->widget_as<ned::EditorWidget>()`. Call `set_text(text, language)` for a host-owned buffer and retrieve edits with `text()`. For a file-backed document, call `open_file(path)` and `save_file()`. Call these methods on the FlexUI owner thread. Each widget has its own document, selection, scroll position, and undo history. Tab events return to the host by default.

Slate embeds the syntax queries from `editor/services/highlight/queries` in both builds. An embedding host can pass a query directory explicitly to `set_text` or `open_file` to use its own Tree-sitter queries. Register the editor font with `ned::register_editor_font(box, font_path)` before rendering. The font is available at `ned/resources/fonts/SourceCodePro-Regular.ttf` and in the standalone runtime's `ned_assets`. The host supplies clipboard access and handles surrounding controls and focus navigation.

Hosts can also mount the complete tabbed workbench through `ned::Workbench::builder(assets)`. Call its `tick()` each frame and `save_all()` before shutdown. Keep the `Box` alive until after the workbench is destroyed.

## CHttp SDK

The optional CHttp profile provides `chttp_client` for code that includes `<http_client/http.h>`. The workbench currently has no HTTP request call sites.

```powershell
$sdk = Join-Path $PWD 'build/ned-chttp-0.2.4-windows-llvm-mingw-x64'
slate exec restore-ned-chttp -- --profile windows-llvm-mingw-x64 --sdk $sdk --packages chttp salts-cnet
$env:NED_CHTTP_SDK_ROOT = $sdk
slate build --preset release-mingw-chttp --targets ned ned_embed
slate test --preset release-mingw-chttp --label ned
```

Use `linux-clang-x64` or `macos-clang-arm64` with the `release-chttp` preset on the corresponding host. CHttp 0.2.4 requires SaltsBase 0.1.17, CMeta 0.1.15, and SaltsUtils 0.1.16 from the build's compatible SDK set. [CHttp release](https://github.com/qigao/chttp/releases/tag/v0.2.4)

## LSP SDK

The default native NED build uses CMake and Ninja to build the pinned upstream framework 1.3.1 from a checksum-verified archive. Slate builds its static library and generated protocol headers in the current build directory. [Pinned LSP framework](https://github.com/leon-bckl/lsp-framework/tree/ded23a93682f7d6085dd428beee7021a8b0e2f40)

```powershell
slate build --target ned
slate test --filter ned_lsp_definition_result_test
```
