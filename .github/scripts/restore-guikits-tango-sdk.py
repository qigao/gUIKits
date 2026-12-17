#!/usr/bin/env python3
"""Restore the pinned native application SDKs for Slate."""

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tarfile
import tempfile


PROFILES = {
    "linux-clang-x64": "linux-x64",
    "linux-clang-arm64": "linux-arm64",
    "macos-clang-arm64": "macos-arm64",
    "windows-llvm-mingw-x64": "windows-x64",
    "windows-msvc-x64": "windows-x64",
    "android-x64": "android-x64",
    "android-arm64": "android-arm64",
}

RELEASES = json.loads(
    (pathlib.Path(__file__).resolve().parents[2] / "tools/slates/SDKReleases.json")
    .read_text(encoding="utf-8"))


def acquire_archive(archives, name, package, profile):
    if name == "gcanvas":
        filename = (f"{package['asset_prefix']}-{package['version']}-slate-{profile}-"
                    f"{package['source_commit'][:12]}.tar")
    else:
        extension = "tar.gz" if name == "toad" else "tar"
        asset_profile = package.get("asset_profiles", {}).get(profile, profile)
        filename = f"{name}-{package['version']}-{asset_profile}.{extension}"
    url = (f"https://github.com/{package['repository']}/releases/download/"
           f"v{package['version']}/{filename}")
    archive = archives / filename
    if not archive.exists():
        partial = archive.with_name(filename + ".part")
        subprocess.run(
            ["curl", "--fail", "--silent", "--show-error", "--location",
             "--proto", "=https", "--proto-redir", "=https",
             "--retry", "3", "--connect-timeout", "15", "--max-time", "300",
             url, "--output", str(partial)], check=True)
        partial.replace(archive)
    with archive.open("rb") as stream:
        actual = hashlib.file_digest(stream, "sha256").hexdigest()
    if actual != package["sha256"][profile]:
        raise RuntimeError(f"Published SDK SHA256 mismatch: {archive}")
    return archive, {"repository": package["repository"],
                     "version": package["version"], "url": url,
                     "sha256": actual}


def prepare_toad_sdk(destination, profile, packages):
    os_name, arch = PROFILES[profile].split("-", maxsplit=1)
    rid = "android-arm64-v8a" if profile == "android-arm64" else PROFILES[profile]
    prefix = destination / rid
    provenance_path = prefix / "toad-sdk-manifest.json"
    provenance = json.loads(provenance_path.read_text(encoding="utf-8"))
    release = packages["toad"]
    expected = {"version": release["version"], "commit": release["source_commit"],
                "profile": profile, "rid": rid}
    for field, value in expected.items():
        if provenance.get(field) != value:
            raise RuntimeError(f"Unexpected Toad SDK {field} in {provenance_path}")

    for dependency, package in (("SaltsBase", "salts-base"), ("CMeta", "cmeta"),
                                ("SaltsUtils", "salts-utils")):
        if provenance["dependencies"].get(dependency) != packages[package]["version"]:
            raise RuntimeError(f"Toad SDK {dependency} does not match the pinned SDK version")

    if os_name == "windows":
        library = "lib/libtoad_script.dll.a"
        runtime = "bin/toad_script.dll"
    else:
        library = "lib/libtoad_script.dylib" if os_name == "macos" else "lib/libtoad_script.so"
        runtime = library
    for path in ("include/toad/script.h", library, runtime):
        if not (prefix / path).is_file():
            raise RuntimeError(f"Missing Toad SDK file: {prefix / path}")

    # Release archives ship the binaries and headers. Describe the dependencies
    # through their separate pinned SDKs so every target stages the same DLLs.
    metadata = prefix / "share/slate/toad_script/pkg.json"
    metadata.parent.mkdir(parents=True, exist_ok=True)
    metadata.write_text(json.dumps({
        "name": "toad_script",
        "version": release["version"],
        "os": os_name,
        "arch": arch,
        "abi": "mingw" if os_name == "windows" else os_name,
        "config": "release",
        "linkage": "shared",
        "public": {"includeDirs": ["../../../include"], "libs": [f"../../../{library}"]},
        "runtimeBins": [f"../../../{runtime}"],
        "runtimeDeps": ["salts", "salts_parser_regex", "data_bind"],
        "dependencyVersions": {
            "salts": packages["salts-base"]["version"],
            "salts_parser_regex": packages["salts-base"]["version"],
            "data_bind": packages["salts-utils"]["version"],
        },
    }, indent=2) + "\n", encoding="utf-8")
    return rid


def export_environment(roots):
    environment = {name: root.as_posix() for name, root in roots.items()}
    # On Linux both Slate and its build outputs use their own ORIGIN runpaths.
    # A job-wide LD_LIBRARY_PATH makes Slate load the target SDK's libsalts.
    if sys.platform == "darwin":
        libraries = os.pathsep.join((root / "lib").as_posix() for root in roots.values())
        previous = os.environ.get("DYLD_LIBRARY_PATH")
        environment["DYLD_LIBRARY_PATH"] = libraries + (os.pathsep + previous if previous else "")
    with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as output:
        for name, value in environment.items():
            output.write(f"{name}={value}\n")
    if os.name == "nt":
        with open(os.environ["GITHUB_PATH"], "a", encoding="utf-8") as output:
            for root in roots.values():
                output.write(str(root / "bin") + "\n")
                output.write(str(root / "lib") + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=pathlib.Path)
    parser.add_argument("--archives", required=True, type=pathlib.Path)
    parser.add_argument("--profile", required=True, choices=PROFILES)
    parser.add_argument("--sdk-set", default="compatible", choices=RELEASES)
    parser.add_argument("--packages", nargs="+")
    parser.add_argument("--export-env", action="store_true")
    args = parser.parse_args()
    packages = RELEASES[args.sdk_set]
    requested = args.packages or [
        name for name in packages if name not in ("toad", "gcanvas")
    ]
    for name in requested:
        if name not in packages or args.profile not in packages[name]["sha256"]:
            parser.error(f"{name} has no pinned published SDK for {args.sdk_set}/{args.profile}")
    args.sdk = args.sdk.resolve()
    args.archives = args.archives.resolve()
    if args.sdk.exists():
        provenance_file = args.sdk / "sdk-provenance.json"
        if provenance_file.is_file():
            existing = json.loads(provenance_file.read_text(encoding="utf-8"))
            if (existing.get("profile") == args.profile and
                    existing.get("sdk_set") == args.sdk_set and
                    all(name in existing.get("packages", {}) and
                        existing["packages"][name].get("sha256") == packages[name]["sha256"][args.profile]
                        for name in requested)):
                roots = {}
                for name in requested:
                    relative = pathlib.Path(name)
                    if name == "toad":
                        rid = "android-arm64-v8a" if args.profile == "android-arm64" else PROFILES[args.profile]
                        relative /= rid
                    roots[packages[name]["environment"]] = args.sdk / relative
                if args.export_env:
                    export_environment(roots)
                print(json.dumps({"roots": {key: value.as_posix() for key, value in roots.items()},
                                  **existing}, indent=2, sort_keys=True))
                return
        raise RuntimeError(f"SDK destination already exists: {args.sdk}")
    args.sdk.parent.mkdir(parents=True, exist_ok=True)
    args.archives.mkdir(parents=True, exist_ok=True)
    receipt = {"schema": 1, "profile": args.profile, "sdk_set": args.sdk_set,
               "packages": {}}
    roots = {}
    with tempfile.TemporaryDirectory(prefix="stun-native-", dir=args.sdk.parent) as temporary:
        stage = pathlib.Path(temporary)
        for name in requested:
            package = packages[name]
            archive, receipt["packages"][name] = acquire_archive(
                args.archives, name, package, args.profile)
            destination = stage / name
            destination.mkdir()
            with tarfile.open(archive) as bundle:
                bundle.extractall(destination, filter="data")
            relative = pathlib.Path(name)
            if name == "toad":
                relative /= prepare_toad_sdk(destination, args.profile, packages)
            roots[package["environment"]] = args.sdk / relative
        (stage / "sdk-provenance.json").write_text(
            json.dumps(receipt, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        stage.rename(args.sdk)
    if args.export_env:
        export_environment(roots)
    print(json.dumps({"roots": {key: value.as_posix() for key, value in roots.items()},
                      **receipt}, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
