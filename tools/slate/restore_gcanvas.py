#!/usr/bin/env python3
"""Restore the pinned gView desktop Slate SDK for this host."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


HOST_PROFILES = {
    "windows-x64": "windows-llvm-mingw-x64",
    "linux-x64": "linux-clang-x64",
    "linux-arm64": "linux-clang-arm64",
    "macos-arm64": "macos-clang-arm64",
}

RELEASES = json.loads(
    (Path(__file__).resolve().parents[2] / "tools/slates/SDKReleases.json")
    .read_text(encoding="utf-8")
)
GCANVAS = RELEASES["compatible"]["gcanvas"]
VERSION = GCANVAS["version"]
ASSET_PREFIX = GCANVAS["asset_prefix"]
PRODUCER = GCANVAS["source_commit"]
SHADER_DEPS = GCANVAS["shader_dependencies"]
RELEASE = f"https://github.com/{GCANVAS['repository']}/releases/download/v{VERSION}"
PACKAGES = {
    host: (profile, GCANVAS["sha256"][profile])
    for host, profile in HOST_PROFILES.items()
    if profile in GCANVAS["sha256"]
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
            or dependencies.get("salts-base", {}).get("version") != SHADER_DEPS["salts-base"]
            or dependencies.get("cmeta", {}).get("version") != SHADER_DEPS["cmeta"]):
        raise ValueError("unexpected gCanvas shader runtime dependencies")
    components = set(provenance["components"])
    required = {"gcanvas_core", "gcanvas_vulkan", "gcanvas_window",
                "gcanvas_shader_runtime", "graphlayout", "tango", "tango_test_headers"}
    if missing := required - components:
        raise ValueError(f"missing SDK packages: {', '.join(sorted(missing))}")
    components.update(("gcanvas_glfw_desktop", "gcanvas_vulkan_loader"))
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
        filename = f"{ASSET_PREFIX}-{VERSION}-slate-{profile}-{PRODUCER[:12]}.tar"
        with TemporaryDirectory(dir=destination.parent) as temporary:
            directory = Path(temporary)
            archive = directory / filename
            subprocess.run(
                ["curl", "--fail", "--silent", "--show-error", "--location",
                 "--proto", "=https", "--proto-redir", "=https", "--retry", "3",
                 "--connect-timeout", "15", "--max-time", "300",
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
        raise SystemExit(f"gView SDK {VERSION} for {args.host}: {error}") from error
    print(f"gView SDK {VERSION} is available in {destination}")


if __name__ == "__main__":
    main()
