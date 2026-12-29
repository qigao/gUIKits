"""Apply optional features or sanitizer flags without modifying the source project."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MOBILE = {"media-devices", "video-frames", "video-surface", "turbo-camera",
          "turbo-playback", "turbo-audio", "turbo-video"}
FEATURES = {
    "native": {"lucid-embed"} | ({"media-devices"} if os.name == "nt" else set()),
    "windows-llvm-mingw": {"lucid-embed", "media-devices"},
    "linux-clang": {"lucid-embed"},
    "macos-clang": {"lucid-embed"},
    "android-ndk-arm64": MOBILE | {"turbo-rtc", "meeting-android", "relay-android"},
    "ios-clang-arm64": MOBILE | {"metal", "moltenvk"},
}


def configure(manifest, preset, features, sanitize):
    requested = set(features.split(",")) if features else set()
    unknown = requested - FEATURES[preset]
    if unknown:
        raise ValueError(f"Unsupported features for {preset}: {', '.join(sorted(unknown))}")
    if {"metal", "moltenvk"} <= requested:
        raise ValueError("Select one iOS renderer")
    if "turbo-audio" in requested:
        requested.add("turbo-playback")
    if "turbo-camera" in requested:
        requested.add("video-surface")
    if "video-surface" in requested:
        requested.add("video-frames")

    settings = manifest["presets"][preset]
    if sanitize:
        if preset != "linux-clang" or sanitize != "address,undefined":
            raise ValueError("Use --preset linux-clang --sanitize address,undefined")
        # A debug build must not inherit the release NDEBUG or runtime flags.
        base = manifest["presets"][settings.pop("inherits")]
        settings.update(config=base["config"], cStd="gnu11", cxxStd=base["cxxStd"], options={
            "optimization": "none", "debugInfo": "full", "exceptions": True, "rtti": True,
            "sanitizers": sanitize, "cFlags": ["-fno-omit-frame-pointer"],
            "cxxFlags": ["-fno-omit-frame-pointer"],
        })
    if requested:
        settings["features"] = sorted(requested)
    return settings


def build_environment(root, manifest):
    # The project's declared environment variables are all paths. Resolve them
    # relative to the checkout, including CI's relative SDK paths, before Slate
    # changes its root. Never write local .env values into generated manifests.
    keys = set(manifest["env"])
    for fragment in manifest["include"]:
        keys.update(json.loads((root / fragment).read_text(encoding="utf-8")).get("env", []))
    env = os.environ.copy()
    dotenv = root / ".env"
    if dotenv.is_file():
        for line in dotenv.read_text(encoding="utf-8-sig").splitlines():
            name, _, value = line.partition("=")
            name, value = name.strip(), value.strip()
            if name in keys:
                if value.startswith(("'", '"')) and value.endswith(value[0]):
                    value = value[1:-1]
                env.setdefault(name, value)
    for key in keys:
        if env.get(key) and not Path(env[key]).is_absolute():
            env[key] = str((root / env[key]).resolve())
    return env


def project_view(root, manifest, key):
    # Slate 0.1.28 reads features and sanitizers only from slate.json. Give
    # each combination a stable root so concurrent builds and Ninja regeneration
    # never depend on another configuration's files.
    view = root / "out" / "slate-options" / key
    view.mkdir(parents=True, exist_ok=True)
    if view.resolve() != view:
        raise ValueError(f"Unexpected redirect for generated project: {view}")
    for name in ("gUIkits", "charts", "shared", "tools", "vendor", "assets", ".github", "build"):
        source, link = root / name, view / name
        if not source.is_dir():
            continue
        if not link.exists():
            try:
                if os.name == "nt":
                    import _winapi
                    _winapi.CreateJunction(str(source), str(link))
                else:
                    link.symlink_to(source, target_is_directory=True)
            except FileExistsError:
                pass  # Another build created the same link.
        if not link.samefile(source):
            raise ValueError(f"Unexpected project link: {link}")
    path = view / "slate.json"
    content = json.dumps(manifest, indent=2) + "\n"
    if not path.is_file() or path.read_text(encoding="utf-8") != content:
        with tempfile.NamedTemporaryFile("w", dir=view, encoding="utf-8", delete=False) as tmp:
            tmp.write(content)
        os.replace(tmp.name, path)
    return view


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("action", choices=["build", "gen", "test", "install", "graph", "run", "doctor"])
    parser.add_argument("--preset", choices=FEATURES, default="native")
    parser.add_argument("--features", default="", help="Comma-separated optional feature names")
    parser.add_argument("--sanitize", choices=["address,undefined"])
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--prefix", type=Path)
    parser.add_argument("--slate", default="slate")
    end = argv.index("--") if "--" in argv else len(argv)
    args, rest = parser.parse_known_args(argv[:end])
    if any(arg.split("=")[0] in ("--root", "--platform", "--compiler") for arg in rest):
        parser.error("Use --preset to select the platform and compiler")
    root, env = ROOT, None
    if args.features or args.sanitize:
        manifest = json.loads((ROOT / "slate.json").read_text(encoding="utf-8"))
        try:
            settings = configure(manifest, args.preset, args.features, args.sanitize)
            digest = hashlib.sha256(json.dumps(settings, sort_keys=True).encode()).hexdigest()[:12]
            key = f"{args.preset}-{digest}"
            root = project_view(ROOT, manifest, key)
            env = build_environment(ROOT, manifest)
        except ValueError as error:
            parser.error(str(error))
        if not args.build_dir:
            args.build_dir = ROOT / "out" / key
    command = [args.slate, args.action, "--root", root, "--preset", args.preset]
    if args.build_dir:
        command.extend(["--build-dir", args.build_dir.absolute()])
    if args.prefix:
        command.extend(["--prefix", args.prefix.absolute()])
    return subprocess.run([*command, *rest, *argv[end:]], cwd=ROOT, env=env).returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
