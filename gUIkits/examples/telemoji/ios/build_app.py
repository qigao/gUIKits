"""Build the Telemoji iPhoneOS executable with Slate and assemble its app bundle."""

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
TELEMOJI = IOS.parent
ROOT = IOS.parents[3]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk-bundle", type=Path,
                        help="Parent directory of the iPhoneOS Salts, CMeta, Toad and gCanvas SDKs")
    parser.add_argument("--vcpkg-root", type=Path, help="vcpkg tree containing the arm64-ios triplet")
    parser.add_argument("--gcanvas-source", type=Path, help="gCanvas checkout matching the iOS SDK")
    parser.add_argument("--output", type=Path, default=ROOT / "build" / "ios-telemoji")
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("The Telemoji iOS preset requires macOS with the Xcode iPhoneOS SDK")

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

    output = args.output.resolve()
    moltenvk = (Path(env["TELEMOJI_MOLTENVK_ROOT"]).resolve()
                if env.get("TELEMOJI_MOLTENVK_ROOT") else restore_moltenvk(output / "dependencies"))
    env["TELEMOJI_MOLTENVK_ROOT"] = str(moltenvk)
    native = output / "native"
    subprocess.run(["slate", "install", "--preset", "telemoji-ios", "--target", "guikits_ios_telemoji",
                    "--build-dir", str(output / "slate"), "--prefix", str(native),
                    "--components", "runtime"], cwd=ROOT, env=env, check=True)

    prepare = runpy.run_path(str(TELEMOJI / "prepare_emoji_font.py"))["prepare"]
    font, license_path = prepare(output / "emoji-font")
    with (IOS / "Info.plist").open("rb") as source:
        info = plistlib.load(source)
    bundle = output / "Telemoji.app"
    bundle.mkdir(parents=True, exist_ok=True)
    with (bundle / "Info.plist").open("wb") as destination:
        plistlib.dump(info, destination)
    shutil.copy2(native / "bin" / "guikits_ios_telemoji", bundle / info["CFBundleExecutable"])
    frameworks = bundle / "Frameworks"
    frameworks.mkdir(exist_ok=True)
    for library in native.rglob("*.dylib"):
        shutil.copy2(library, frameworks / library.name)
    shutil.copy2(TELEMOJI / "demo-data.json", bundle / "demo-data.json")
    shutil.copy2(font, bundle / font.name)
    shutil.copy2(license_path, bundle / "TelemojiEmoji-OFL.txt")
    if (moltenvk / "LICENSE").is_file():
        shutil.copy2(moltenvk / "LICENSE", bundle / "MoltenVK-LICENSE.txt")
    print(bundle)


if __name__ == "__main__":
    main()
