"""Check a runtime,dev installation of the gUIkits, gCharts, Markdown and OpenUI desktop SDK."""

import argparse
import json
from pathlib import Path


def check_ui_dependencies(packages):
    """Check that desktop hosting and Toad remain independent optional adapters."""
    expected = {
        "gUIkits": {"gUIkits"},
        "gUIkits_toad": {"gUIkits", "gUIkits_toad"},
        "gUIkits_host": {"gUIkits", "gUIkits_host"},
    }
    for name, allowed in expected.items():
        pkg = json.loads((packages / name / "pkg.json").read_text(encoding="utf-8"))
        if pkg["os"] != "windows":
            continue
        modules = {Path(entry).stem for entry in pkg["runtimeBins"]
                   if Path(entry).name.startswith("gUIkits")}
        if modules != allowed:
            raise ValueError(f"Unexpected runtime modules for {name}: {sorted(modules)}")
        # MinGW import libraries list exported symbols, excluding private imports.
        archive = (packages.parent.parent / "lib" / f"lib{name}.dll.a").read_bytes()
        if b"__imp_json_" in archive or b"__imp_cmeta_" in archive:
            raise ValueError(f"{name} exports symbols from json_parser or cmeta")
        if ("toad_script" in pkg.get("runtimeDeps", [])) != (name == "gUIkits_toad"):
            raise ValueError(f"Incorrect Toad runtime dependency for {name}")


def check_render_package(prefix, name, headers, modules):
    directory = prefix / "share" / "slate" / name
    pkg = json.loads((directory / "pkg.json").read_text(encoding="utf-8"))
    if pkg["name"] != name or pkg.get("linkage") != "shared":
        raise ValueError(f"Expected the shared {name} package")
    include = prefix / "include"
    if include not in {(directory / path).resolve() for path in pkg["public"]["includeDirs"]}:
        raise ValueError(f"{name} does not export its public include directory")
    for header in headers:
        if not (include / name / header).is_file():
            raise ValueError(f"Missing {name} SDK header: {header}")
    for group in (pkg["public"]["libs"], pkg["runtimeBins"]):
        if not group:
            raise ValueError(f"Missing {name} link or runtime files")
        for entry in group:
            path = (directory / entry).resolve()
            if not path.is_relative_to(prefix) or not path.is_file():
                raise ValueError(f"Invalid {name} SDK path: {path}")
    if pkg["os"] == "windows":
        runtime = {Path(item).name for item in pkg["runtimeBins"]}
        missing = {f"{module}.dll" for module in modules} - runtime
        if missing:
            raise ValueError(f"Missing {name} runtime dependencies: {sorted(missing)}")
        if name != "openui" and "openui.dll" in runtime:
            raise ValueError("The Markdown renderer must work without OpenUI")
        lib = f"lib{name}.dll.a"
        if lib not in {Path(item).name for item in pkg["public"]["libs"]}:
            raise ValueError(f"Missing import library for {name}")
        # LLVM-MinGW encodes the length of a namespace in the symbol name.
        archive = (prefix / "lib" / lib).read_bytes()
        scope = f"{len(name)}{name}".encode()
        if any(b"__imp__ZN" + const + scope + b"6detail" in archive for const in (b"", b"K")):
            raise ValueError(f"Private {name} functions exported from the shared library")
        if name == "openui" and b"__imp__ZN6openui6Stream6append" not in archive:
            raise ValueError("Missing public openui::Stream::append")
        if name == "markdown" and any(symbol in archive for symbol in (
                b"__imp__ZN6openui", b"__imp__ZN8markdown6Stream6append", b"AgentStreamSession")):
            raise ValueError("OpenUI symbols belong to openui.dll")


def check_markdown(prefix):
    check_render_package(prefix, "markdown", ("export.h", "renderer.h", "streaming_widget.h"),
                         ("markdown", "gUIkits", "gCharts"))
    for header in ("openui.h", "agent_stream.h", "agent_preview.h", "streaming.h"):
        if (prefix / "include" / "markdown" / header).exists():
            raise ValueError(f"Obsolete OpenUI header: markdown/{header}. Install into a clean SDK prefix.")


def check_openui(prefix):
    check_markdown(prefix)
    check_render_package(prefix, "openui", ("export.h", "openui.h", "protocol.h", "agent_stream.h",
                                            "agent_preview.h", "streaming.h"),
                         ("openui", "markdown", "gUIkits", "gCharts"))


def check(prefix):
    check_openui(prefix)
    static_targets = {"gUIkits_motion", "gUIkits_presets", "gcanvas_renderer", "gUIkits_host_static"}
    for name in ("gUIkits_host_static", "gUIkits_platform"):
        pkg = json.loads((prefix / "share/slate" / name / "pkg.json").read_text(encoding="utf-8"))
        if "GUIKITS_HOST_STATIC" not in pkg["public"]["defines"] or any(
                "gUIkits_host" in f for f in pkg["runtimeBins"]):
            raise ValueError(f"{name} must link without the host DLL")
        if pkg["os"] == "windows" and "gUIkits.dll" not in {Path(f).name for f in pkg["runtimeBins"]}:
            raise ValueError(f"{name} must share the UI runtime")
    archives = {prefix / "lib" / f"lib{name}.a" for name in static_targets}
    for archive in prefix.rglob("*.a"):
        if not archive.name.endswith(".dll.a") and archive not in archives:
            raise ValueError(f"Static archive in shared SDK: {archive}")

    # Presets ship separately from the UI runtime.
    for name in ("daisyui", "shadcn", "mobile_ui"):
        header = prefix / "include" / "gUIkits" / "presets" / f"{name}.h"
        if not header.is_file() or f"{name}_style_layer()".encode() not in header.read_bytes():
            raise ValueError(f"Missing native style preset: {header}")

    packages = prefix / "share" / "slate"
    check_ui_dependencies(packages)
    targets = {"gUIkits", "gUIkits_toad", "gUIkits_host", "gCharts", "markdown", "openui"}
    for header in ("export.h", "core/box.h", "core/widget.h", "core/presentation.h", "core/widget_registry.h",
                   "components/desktop_commands.h", "components/command_bar_widget.h",
                   "components/status_bar_widget.h", "components/virtual_tree_widget.h",
                   "components/registry.h", "components/mobile_widgets.h",
                   "components/modal_widget.h", "components/spinner_widget.h",
                   "components/button_widget.h", "components/checkbox_widget.h",
                   "components/radio_widget.h", "components/switch_widget.h",
                   "components/slider_widget.h", "components/progressbar_widget.h",
                   "computed_style.h",
                   "application/application.h", "tailwindcss.h", "style_engine.h", "motion/timeline.h",
                   "interaction/navigation.h"):
        if not (prefix / "include" / "gUIkits" / header).is_file():
            raise ValueError(f"Missing public header: {header}")
    element = (prefix / "include" / "gUIkits" / "core" / "element.h").read_bytes()
    for symbol in (b" set_tag(", b" tag()", b" id()", b" dirty_style()", b" dirty_layout()",
                   b" dirty_paint()", b"ComputedStyle* computed_style", b"set_element_id(Symbol"):
        if symbol in element:
            raise ValueError(f"Obsolete Element API in SDK: {symbol.decode()}")
    if any((prefix / "include").rglob("element_style_access.h")):
        raise ValueError("Mutable style access must stay internal")
    retired_api = (b"GUIKITS_LEGACY_STYLES", b"CssLoadOptions", b"CssLoadResult",
                   b"CssDiagnostic", b"css_diagnostics", b"load_stylesheet", b"replace_stylesheet",
                   b"remove_stylesheet", b"utility_stylesheet_size", b"emit_css", b"cached_token_count")
    for header in (prefix / "include" / "gUIkits").rglob("*.h"):
        source = header.read_bytes()
        for symbol in retired_api + (b"load_css(", b"parse_css(", b"append_css(", b" stylesheet("):
            if symbol in source:
                raise ValueError(f"Obsolete stylesheet API {symbol.decode()} in {header}")
    for retired in ("gUIkits_widgets", "gUIkits_core", "gUIkits_application", "gUIkits_tailwind", "gUIkits_components"):
        if (packages / retired).exists():
            raise ValueError(f"Obsolete target in installation: {retired}")
    for name in static_targets | {"gUIkits_interaction", "gUIkits_platform"}:
        manifest = packages / name / "pkg.json"
        spec = json.loads(manifest.read_text(encoding="utf-8"))
        library = {"gUIkits_interaction": "gUIkits_motion", "gUIkits_platform": "gUIkits_host_static"}.get(name, name)
        archive = prefix / "lib" / f"lib{library}.a"
        if not archive.is_file() or archive not in {
                (manifest.parent / lib).resolve() for lib in spec["public"]["libs"]}:
            raise ValueError(f"Missing {library} archive for {name}")
        if name == "gUIkits_presets" and (spec.get("runtimeBins") or spec.get("runtimeDeps")):
            raise ValueError("Static style presets must not require runtime modules")
    imports = {p.name for p in (prefix / "lib").glob("*.dll.a")}
    if imports and imports != {f"lib{name}.dll.a" for name in targets}:
        raise ValueError(f"Unexpected set of import libraries: {sorted(imports)}")
    for manifest in packages.glob("*/pkg.json"):
        pkg = json.loads(manifest.read_text(encoding="utf-8"))
        if pkg.get("linkage") and pkg["name"] not in targets | static_targets | {"gUIkits_interaction"}:
            raise ValueError(f"Unexpected library in SDK: {manifest}")
    # The MinGW runtime and pugixml are external dependencies.
    if imports:
        runtime = {"libc++.dll", "libunwind.dll", "libwinpthread-1.dll",
                   "libpugixml.dll"}
        binaries = {p.name for p in (prefix / "bin").glob("*.dll")}
        unexpected = binaries - runtime - {f"{name}.dll" for name in targets}
        if unexpected:
            raise ValueError(f"Unexpected SDK DLLs: {sorted(unexpected)}")
        # GLAD can be statically linked even when opengl32.dll is absent.
        for module in ("gUIkits", "gUIkits_toad", "gUIkits_host"):
            binary = (prefix / "bin" / f"{module}.dll").read_bytes()
            for symbol in retired_api + (b"liblexbor.dll", b"StyleEngine9parse_css",
                                         b"StyleEngine10append_css", b"Box8load_css",
                                         b"DesktopApplicationBuilder10stylesheet", b"UtilityJit10stylesheet"):
                if symbol in binary:
                    raise ValueError(f"Obsolete stylesheet symbol {symbol.decode()} in {module}")
        host = (prefix / "bin" / "gUIkits_host.dll").read_bytes()
        if b"vulkan-1.dll" not in host or any(symbol in host for symbol in (
                b"glfwGetProcAddress", b"glfwMakeContextCurrent", b"glCreateShader",
                b"6opengl14create_context", b"create_external_opengl_renderer")):
            raise ValueError("gUIkits_host.dll requires a Vulkan-only gCanvas window SDK")
    for name in targets:
        manifest = packages / name / "pkg.json"
        pkg = json.loads(manifest.read_text(encoding="utf-8"))
        if pkg.get("linkage") != "shared":
            raise ValueError(f"Expected shared linkage for {name}")
        libraries = pkg["public"]["libs"]
        runtime = pkg["runtimeBins"]
        if not libraries or not runtime:
            raise ValueError(f"Missing link or runtime files for {name}")
        for entry in libraries + runtime:
            path = (manifest.parent / entry).resolve()
            if not path.is_relative_to(prefix) or not path.is_file():
                raise ValueError(f"{name} references a file outside the installation or missing: {path}")
        if pkg["os"] == "windows":
            if f"{name}.dll" not in {Path(f).name for f in runtime}:
                raise ValueError(f"Missing {name}.dll in runtimeBins")
            if f"lib{name}.dll.a" not in {Path(f).name for f in libraries}:
                raise ValueError(f"Missing import library for {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--markdown-only", dest="check", action="store_const", const=check_markdown,
                      help="Check a standalone Markdown installation")
    mode.add_argument("--openui-only", dest="check", action="store_const", const=check_openui,
                      help="Check a standalone OpenUI installation")
    parser.set_defaults(check=check)
    args = parser.parse_args()
    args.check(args.prefix.resolve())
