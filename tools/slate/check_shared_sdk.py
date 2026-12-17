"""Check a runtime,dev installation of the gUIkits, gCharts and Markdown desktop SDK."""

import argparse
import json
from pathlib import Path


def check(prefix):
    for archive in prefix.rglob("*.a"):
        if not archive.name.endswith(".dll.a"):
            raise ValueError(f"Static archive in shared SDK: {archive}")

    styles = prefix / "share" / "gUIkits"
    for name in ("daisyui/themes.styles.json", "daisyui/daisy_components.styles.json",
                 "shadcn/themes.styles.json", "shadcn/components.styles.json"):
        path = styles / name
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Missing native styles: {path}")

    packages = prefix / "share" / "slate"
    targets = {"gUIkits", "gCharts", "markdown"}
    imports = {p.name for p in (prefix / "lib").glob("*.dll.a")}
    if imports and imports != {f"lib{name}.dll.a" for name in targets}:
        raise ValueError(f"Expected only three import libraries, found {sorted(imports)}")
    for manifest in packages.glob("*/pkg.json"):
        pkg = json.loads(manifest.read_text(encoding="utf-8"))
        if pkg.get("linkage") and pkg["name"] not in targets:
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
        ui = (prefix / "bin" / "gUIkits.dll").read_bytes()
        if any(name in ui for name in (b"liblexbor.dll", b"load_stylesheet", b"replace_stylesheet",
                                       b"StyleEngine9parse_css", b"Box8load_css")):
            raise ValueError("The desktop SDK must not include the text stylesheet API")
        if b"vulkan-1.dll" not in ui or any(symbol in ui for symbol in (
                b"glfwGetProcAddress", b"glfwMakeContextCurrent", b"glCreateShader",
                b"6opengl14create_context", b"create_external_opengl_renderer")):
            raise ValueError("gUIkits.dll requires a Vulkan-only gCanvas window SDK")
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
    check(parser.parse_args().prefix.resolve())
