"""Build an iPhoneOS example with Slate and assemble its app bundle."""

import argparse
import os
from pathlib import Path
import plistlib
import runpy
import shutil
import subprocess
import sys

from moltenvk_sdk import restore_moltenvk

IOS = Path(__file__).resolve().parent
EXAMPLES = IOS.parents[2] / "examples"
ROOT = IOS.parents[3]


def bundle_info(example, embedded_camera, voice):
    with (example / "ios" / "Info.plist").open("rb") as source:
        info = plistlib.load(source)
    if embedded_camera:
        if not info.get("NSCameraUsageDescription"):
            raise ValueError("Embedded capture requires a camera purpose string")
        info["GUIKitsEmbeddedCamera"] = True
        info["CFBundleDisplayName"] += " Camera"
        info["CFBundleIdentifier"] += ".camera"
    if voice:
        info["NSMicrophoneUsageDescription"] = "Record a voice note for this conversation."
    return info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", choices=["telemoji", "notes"])
    parser.add_argument("--sdk-bundle", type=Path,
                        help="Parent directory of the iPhoneOS Salts, CMeta, Toad and gCanvas SDKs")
    parser.add_argument("--vcpkg-root", type=Path, help="vcpkg tree containing the arm64-ios triplet")
    parser.add_argument("--gcanvas-source", type=Path, help="gCanvas checkout matching the iOS SDK")
    parser.add_argument("--backend", choices=["vulkan", "metal"], default="vulkan")
    parser.add_argument("--embedded-camera", action="store_true",
                        help="Use the shared JPEG attachment screen in Telemoji")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.embedded_camera and args.app != "telemoji":
        parser.error("--embedded-camera requires telemoji")
    if sys.platform != "darwin":
        parser.error("This iOS preset requires macOS with the Xcode iPhoneOS SDK")

    env = os.environ.copy()
    if not env.get("IPHONEOS_SDK_ROOT"):
        env["IPHONEOS_SDK_ROOT"] = subprocess.check_output(
            ["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], text=True).strip()
    if args.sdk_bundle:
        for name, variable in (("salts-base", "SALTS_BASE_ROOT"), ("cmeta", "CMETA_ROOT"),
                               ("salts-utils", "SALTS_UTILS_ROOT"), ("toad", "TOAD_ROOT"),
                               ("gcanvas", "GCANVAS_SDK_ROOT")):
            env[variable] = str(args.sdk_bundle.resolve() / name)
    if args.vcpkg_root:
        env["GUIKITS_IOS_VCPKG_ROOT"] = str(args.vcpkg_root.resolve())
    if args.gcanvas_source:
        env["TELEMOJI_GCANVAS_SOURCE_ROOT"] = str(args.gcanvas_source.resolve())

    suffix = "-metal" if args.backend == "metal" else ""
    variant = "-camera" if args.embedded_camera else ""
    output = (args.output or ROOT / "build" / f"ios-{args.app}{suffix}{variant}").resolve()
    example = EXAMPLES / ("android_notes" if args.app == "notes" else "telemoji")
    target = f"guikits_ios_{args.app}"
    moltenvk = None
    if args.backend == "vulkan":
        moltenvk = (Path(env["TELEMOJI_MOLTENVK_ROOT"]).resolve()
                    if env.get("TELEMOJI_MOLTENVK_ROOT") else restore_moltenvk(output / "dependencies"))
        env["TELEMOJI_MOLTENVK_ROOT"] = str(moltenvk)
    voice = args.app == "telemoji" and env.get("GUIKITS_TURBOMEDIA_ROOT")
    if voice:
        marker = Path(voice) / "components.txt"
        if marker.is_file():
            platform, *components = marker.read_text().split()
            if platform != "ios":
                parser.error("Expected an iOS media SDK")
            if "audio" not in components:
                voice = None
    features = ["metal" if args.backend == "metal" else "moltenvk"]
    if voice:
        features.append("turbo-audio")
    native = output / "native"
    subprocess.run([sys.executable, ROOT / "tools/slate/with_options.py", "install",
                    "--preset", "ios-clang-arm64", "--features", ",".join(features), "--target", target,
                    "--build-dir", str(output / "slate"), "--prefix", str(native),
                    "--components", "runtime"], cwd=ROOT, env=env, check=True)

    info = bundle_info(example, args.embedded_camera, voice)
    bundle = output / (info["CFBundleName"] + ".app")
    bundle.mkdir(parents=True, exist_ok=True)
    if voice:
        shutil.copytree(Path(voice) / "licenses", bundle / "AudioLicenses", dirs_exist_ok=True)
    with (bundle / "Info.plist").open("wb") as destination:
        plistlib.dump(info, destination)
    shutil.copy2(native / "bin" / target, bundle / info["CFBundleExecutable"])
    frameworks = bundle / "Frameworks"
    frameworks.mkdir(exist_ok=True)
    for library in native.rglob("*.dylib"):
        shutil.copy2(library, frameworks / library.name)
    if args.app == "notes":
        for name in ("studio-ui-sc.otf", "studio-code-sc.otf", "OFL-Noto.txt"):
            shutil.copy2(EXAMPLES / "fonts" / name, bundle / name)
        for asset in (example / "src/main/assets").iterdir():
            if asset.is_file():
                shutil.copy2(asset, bundle / asset.name)
    else:
        prepare = runpy.run_path(str(example / "prepare_emoji_font.py"))["prepare"]
        font, license_path = prepare(output / "emoji-font")
        shutil.copy2(example / "demo-data.json", bundle / "demo-data.json")
        shutil.copy2(font, bundle / font.name)
        shutil.copy2(license_path, bundle / "TelemojiEmoji-OFL.txt")
    if moltenvk and (moltenvk / "LICENSE").is_file():
        shutil.copy2(moltenvk / "LICENSE", bundle / "MoltenVK-LICENSE.txt")
    print(bundle)


if __name__ == "__main__":
    main()
