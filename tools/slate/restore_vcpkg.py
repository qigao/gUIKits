#!/usr/bin/env python3
"""Restore the pinned shared overlay and run the project vcpkg install."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile


def restore_overlay(root):
    lock = json.loads((root / "tools/slates/SharedPorts.json").read_text(encoding="utf-8"))
    revision = lock["revision"]
    archive_root = f"vcpkg-cache-{revision}"
    target = root / "build/dependencies" / f"vcpkg-cache-{revision[:7]}"
    receipt = target / "VcpkgPorts.json"

    def ready():
        return (receipt.is_file() and json.loads(receipt.read_text(encoding="utf-8")) == lock
                and all((target / "ports" / port / "portfile.cmake").is_file()
                        for port in lock["ports"]))

    if target.exists():
        if ready():
            return
        raise RuntimeError(f"Invalid shared port staging directory: {target}")

    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vcpkg-cache-", dir=target.parent) as temporary:
        scratch = Path(temporary)
        archive = scratch / "overlay.tar.gz"
        subprocess.run([
            "curl", "--fail", "--silent", "--show-error", "--location",
            "--proto", "=https", "--proto-redir", "=https",
            "--retry", "3", "--connect-timeout", "15", "--max-time", "300",
            f"https://codeload.github.com/qigao/vcpkg-cache/tar.gz/{revision}",
            "--output", str(archive),
        ], check=True)
        with archive.open("rb") as data:
            if hashlib.file_digest(data, "sha256").hexdigest() != lock["sha256"]:
                raise RuntimeError(f"Shared port archive SHA256 mismatch for {revision}")
        with tarfile.open(archive) as bundle:
            members = tuple(bundle.getmembers())
            for port in lock["ports"]:
                prefix = f"{archive_root}/ports/{port}"
                selected = [member for member in members if member.name.startswith(prefix + "/")]
                if not any(member.name == prefix + "/portfile.cmake" and member.isfile()
                           for member in selected):
                    raise RuntimeError(f"Shared port archive does not contain {port}")
                bundle.extractall(scratch, members=selected, filter="data")
        staged = scratch / archive_root
        (staged / receipt.name).write_text(json.dumps(lock) + "\n", encoding="utf-8")
        try:
            staged.rename(target)
        except OSError:
            if not ready():
                raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("vcpkg", type=Path)
    parser.add_argument("manifest_root", type=Path)
    parser.add_argument("install_root", type=Path)
    parser.add_argument("options", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    restore_overlay(args.manifest_root)
    env = {**os.environ, "VCPKG_ROOT": str(args.vcpkg.parent)}
    return subprocess.run([
        str(args.vcpkg), "install",
        f"--x-manifest-root={args.manifest_root}",
        f"--x-install-root={args.install_root}",
        *args.options,
    ], env=env).returncode


if __name__ == "__main__":
    raise SystemExit(main())
