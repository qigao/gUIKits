#!/usr/bin/env python3
"""Restore the pinned gCanvas and GraphLayout Slate SDK for this host."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


VERSION = "0.0.4"
PRODUCER = "703b1ac806b632ceb8202f38cd0ed934ba28ecf9"
RELEASE = f"https://github.com/qigao/gCanvas/releases/download/v{VERSION}"
PACKAGES = {
    "windows-x64": (
        "windows-llvm-mingw-x64",
        "c8d5244e749a6f7c7d3d3f5d0bc514460b1b180952c38e694a63beee2d58a4fb",
    ),
    "linux-x64": (
        "linux-clang-x64",
        "eb1d76597909926e6f0c10a6be2952ba83516d14af25e4660a8e0a2901b1ab83",
    ),
    "linux-arm64": (
        "linux-clang-arm64",
        "82e53279e53d095a0afab4b62bd5a75a342a332051ce37c89468ee7f527b041b",
    ),
    "macos-arm64": (
        "macos-clang-arm64",
        "2f16a749e1ddc6cfd1f11551e83d5879172e0358bfd5e1ee37f99d517f41bec6",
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
    components = set(provenance["components"])
    components.update(("gcanvas_glad", "gcanvas_glfw_desktop", "gcanvas_vulkan_loader"))
    for name in sorted(components):
        path = prefix / "share" / "slate" / name / "pkg.json"
        package = json.loads(path.read_text(encoding="utf-8"))
        identity = tuple(package.get(key) for key in ("name", "version", "os", "arch", "abi"))
        if identity != (name, VERSION, os_name, arch, abi):
            raise ValueError(f"unexpected Slate package identity in {path}")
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
