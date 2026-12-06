#!/usr/bin/env python3
"""Restore the pinned gCanvas and GraphLayout Slate SDK for this host."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


VERSION = "0.0.9"
PRODUCER = "212b70b71fceef13001bc3d91838758b5ade4aa7"
RELEASE = f"https://github.com/qigao/gCanvas/releases/download/v{VERSION}"
PACKAGES = {
    "windows-x64": (
        "windows-llvm-mingw-x64",
        "904bb75aeedf74caf6e098dec15b4cbed46493e638e7710473b8aff97259baf7",
    ),
    "linux-x64": (
        "linux-clang-x64",
        "22f6b9ca1d4713cfcbcb2a548e5e0a3cf4113e812e889c5040fd9202d8fc6892",
    ),
    "linux-arm64": (
        "linux-clang-arm64",
        "2e0951f9ce9b3266603f2ad45575085e7a3e9464df2fb60e31f20fa85362a1ac",
    ),
    "macos-arm64": (
        "macos-clang-arm64",
        "f0c22c3cefa44f8e888fb4db661247203b993cd1c93e06904139e5e18195bee6",
    ),
}


def verify_sdk(prefix, host):
    profile, _ = PACKAGES[host]
    os_name, arch = host.split("-")
    abi = "mingw" if os_name == "windows" else os_name
    provenance = json.loads((prefix / "sdk-provenance.json").read_text(encoding="utf-8"))
    if (provenance.get("version"), provenance.get("source_commit"),
            provenance.get("profile")) != (VERSION, PRODUCER, profile):
        raise ValueError("unexpected SDK release or profile")
    dependencies = provenance.get("shader_dependencies", {})
    if (provenance.get("shader_runtime") is not True
            or dependencies.get("salts-base", {}).get("version") != "0.1.8"
            or dependencies.get("cmeta", {}).get("version") != "0.1.7"):
        raise ValueError("unexpected gCanvas shader runtime dependencies")
    components = set(provenance["components"])
    required = {"gcanvas_core", "gcanvas_shader_runtime", "graphlayout"}
    if not required.issubset(components):
        raise ValueError("shader runtime or GraphLayout SDK package missing")
    components.update(("gcanvas_glad", "gcanvas_glfw_desktop", "gcanvas_vulkan_loader"))
    for name in sorted(components):
        path = prefix / "share" / "slate" / name / "pkg.json"
        package = json.loads(path.read_text(encoding="utf-8"))
        identity = tuple(package.get(key) for key in ("name", "version", "os", "arch", "abi"))
        if identity != (name, VERSION, os_name, arch, abi):
            raise ValueError(f"unexpected Slate package identity in {path}")
        if name == "gcanvas_core" and (
            package.get("public", {}).get("defines", {}).get("GCANVAS_ENABLE_SHADER_RUNTIME") != "1"
        ):
            raise ValueError("gCanvas Core package does not enable the shader runtime")
    for name in provenance["archives"].values():
        if not (prefix / "lib" / name).is_file():
            raise ValueError(f"missing SDK library {name}")


def restore(root, host):
    profile, digest = PACKAGES[host]
    destination = root.resolve() / host
    destination.parent.mkdir(parents=True, exist_ok=True)
    if not destination.exists():
        filename = f"gcanvas-{VERSION}-slate-{profile}-{PRODUCER[:12]}.tar"
        with TemporaryDirectory(dir=destination.parent) as temporary:
            directory = Path(temporary)
            archive = directory / filename
            subprocess.run(
                ["curl", "--fail", "--silent", "--show-error", "--location",
                 "--proto", "=https", "--proto-redir", "=https", "--retry", "3",
                 "--output", str(archive), f"{RELEASE}/{filename}"],
                check=True,
            )
            with archive.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                    raise ValueError(f"SHA-256 mismatch for {filename}")
            stage = directory / "sdk"
            subprocess.run(["slate", "fs", "unpack", str(archive), str(stage)], check=True)
            verify_sdk(stage, host)
            try:
                stage.rename(destination)
            except OSError:
                if not destination.is_dir():
                    raise
    verify_sdk(destination, host)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--host", required=True, choices=PACKAGES)
    args = parser.parse_args()
    try:
        destination = restore(args.root, args.host)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"gCanvas SDK {VERSION} for {args.host}: {error}") from error
    print(f"gCanvas SDK {VERSION} is available in {destination}")


if __name__ == "__main__":
    main()
