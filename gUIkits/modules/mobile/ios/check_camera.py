"""Compile the camera adapters and their runtime Metal shader on macOS."""

from pathlib import Path
import argparse
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def metal_source():
    host = (HERE / "hdr_surface.cpp").read_text(encoding="utf-8")

    def literal(source, name, delimiter):
        pattern = rf'{name}\[\] = R"{delimiter}\((.*?)\){delimiter}"'
        return re.search(pattern, source, re.S).group(1)

    parts = [literal(host, "preamble", "msl")]
    for name in ("hdr_color", "raw_color"):
        path = HERE.parent / "video" / (name + ".h")
        parts.append(literal(path.read_text(encoding="utf-8"), name, "shader"))
    parts.append(literal(host, "shader", "msl"))
    return "".join(parts)


def main():
    from build_app import EXAMPLES, bundle_info

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundles-only", action="store_true", help="Check plist variants without Xcode")
    args = parser.parse_args()
    notes = bundle_info(EXAMPLES / "android_notes", False, False)
    assert "GUIKitsEmbeddedCamera" not in notes and "NSCameraUsageDescription" not in notes
    for voice in (False, True):
        for embedded in (False, True):
            info = bundle_info(EXAMPLES / "telemoji", embedded, voice)
            assert info["NSCameraUsageDescription"]
            assert info.get("GUIKitsEmbeddedCamera", False) is embedded
            assert info["CFBundleIdentifier"] == "org.flexui.telemoji" + (".camera" if embedded else "")
            assert info["CFBundleDisplayName"] == ("Telemoji Camera" if embedded else "Telemoji")
            assert ("NSMicrophoneUsageDescription" in info) is voice
    print("PASS iOS camera, system picker, voice combinations and Notes bundle settings")
    if args.bundles_only:
        return
    xcrun = ["xcrun", "--sdk", "iphoneos"]
    subprocess.run(xcrun + ["clang++", "-fsyntax-only", "-std=c++17", "-x", "objective-c++",
                            "-arch", "arm64", "-miphoneos-version-min=16.0", "-fobjc-arc",
                            "-I../include", "hdr_surface.cpp"],
                   cwd=HERE, check=True)
    subprocess.run(xcrun + ["clang++", "-fsyntax-only", "-std=c++17", "-x", "objective-c++",
                            "-arch", "arm64", "-miphoneos-version-min=15.0", "-fobjc-arc",
                            "-I../include", "camera_outputs.cpp", "photo_controller.cpp",
                            "ios_attachments.cpp"],
                   cwd=HERE, check=True)
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "camera.metal"
        source.write_text(metal_source(), encoding="utf-8")
        subprocess.run(xcrun + ["metal", "-c", str(source), "-o", str(source.with_suffix(".air"))],
                       check=True)
    print("PASS iOS camera Objective-C++ and Metal compilation")


if __name__ == "__main__":
    main()
