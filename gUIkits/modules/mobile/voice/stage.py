"""Stage independent TurboMedia components for one ABI and one feature set."""
import argparse
from pathlib import Path
import shutil

RTC_LIBS = ("turbo_media_rtc_client", "turbo_media_rtc", "turbo_media_datachannel",
            "turbo_media_codec", "SaltsICE", "chttp_client", "cnet", "salts_crypto",
            "data_bind", "salts_parser_regex")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("source", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    parser.add_argument("--lib", type=Path, help="Native TurboMedia static archive directory")
    parser.add_argument("--vcpkg", type=Path, help="Target vcpkg triplet directory")
    parser.add_argument("--rtc-runtime", type=Path, help="Android RTC runtime directory")
    parser.add_argument("--component", action="append", choices=["playback", "audio", "video", "rtc", "surface", "camera", "devices"],
                        help="Repeat for combined builds. Defaults to audio including playback.")
    parser.add_argument("--platform", choices=["android", "ios", "windows"], required=True)
    args = parser.parse_args()
    components = set(args.component or ["audio"])
    if args.platform == "windows" and components != {"devices"}:
        parser.error("Windows staging supports --component devices")
    if "devices" in components:
        components.update({"camera", "playback"})
    if "audio" in components:
        components.add("playback")
    if "camera" in components:
        components.add("surface")
    if components - {"rtc", "surface"} and not args.lib:
        parser.error("Specify --lib for native TurboMedia archives")
    if components - {"rtc"} and not args.vcpkg:
        parser.error("Specify --vcpkg for the target dependencies")
    if "rtc" in components and (args.platform != "android" or not args.rtc_runtime):
        parser.error("RTC requires Android arm64 and --rtc-runtime")

    marker = args.out / "components.txt"
    selection = " ".join([args.platform] + sorted(components))
    if marker.is_file() and marker.read_text().strip() != selection:
        parser.error("Use a separate output directory for a different platform or component set")
    if not marker.exists() and args.out.is_dir() and any(args.out.iterdir()) and components != {"audio", "playback"}:
        parser.error("Use a fresh output directory for optional components")

    files = {}
    codec = args.source / "media/codec"
    capture = args.source / "device_io/capture_playback"
    archives = []
    ports = {}
    if components.intersection({"playback", "camera"}):
        archives.append("capture_playback")
    if "surface" in components:
        ports["libyuv"] = "yuv"
        headers = args.vcpkg / "include/libyuv"
        files["include/libyuv/convert_argb.h"] = headers / "convert_argb.h"
        for header in headers.glob("*.h"):
            files["include/libyuv/" + header.name] = header
    if "camera" in components:
        files["include/turbomedia/capture.h"] = capture / "include/turbomedia/capture.h"
        if args.platform == "android" and "devices" in components:
            files["include/turbomedia/capture_android.h"] = capture / "include/turbomedia/capture_android.h"
        if args.platform in ("android", "windows"):
            ports["libjpeg-turbo"] = "jpeg"
    if "playback" in components:
        files["include/turbomedia/playback.h"] = capture / "include/turbomedia/playback.h"
        ports["miniaudio"] = None
    if "audio" in components:
        archives.append("audio_codec")
        files["include/turbomedia/capture.h"] = capture / "include/turbomedia/capture.h"
        files["include/turbo_audio_codec.h"] = codec / "audio/include/turbo_audio_codec.h"
        for name in ("turbo_export.h", "turbo_codec_types.h"):
            files["include/" + name] = codec / "include" / name
        ports["opus"] = "opus"
        if args.platform == "android":
            ports.update({"libyuv": "yuv", "libjpeg-turbo": "jpeg"})
    if "video" in components:
        archives.append("video_codec")
        files["include/video/turbo_video_codec.h"] = codec / "video/include/turbo_video_codec.h"
        for name in ("turbo_export.h", "turbo_codec_types.h"):
            files["include/video/" + name] = codec / "include" / name
        ports.update({"libvpx": "vpx", "openh264": "openh264", "x265": "x265", "libde265": "de265"})
    if "rtc" in components:
        files["include/rtc/turbo_rtc_client.h"] = args.source / "webrtc/include/turbo_rtc_client.h"
        files["include/rtc/turbo_export.h"] = codec / "include/turbo_export.h"
        for name in RTC_LIBS:
            lib = "lib" + name + ".so"
            files["rtc/" + lib] = args.rtc_runtime / lib
    for name in archives:
        archive = "libturbo_media_" + name + ".a"
        files["lib/" + archive] = args.lib / archive
    for port, lib in ports.items():
        files["licenses/" + port + ".txt"] = args.vcpkg / "share" / port / "copyright"
        if lib:
            archive = "lib/lib" + lib + ".a"
            if args.platform == "windows":
                archive = "lib/lib" + lib + ".dll.a"
                runtime = {"jpeg": "bin/libjpeg-62.dll", "yuv": "bin/libyuv.dll"}[lib]
                files[runtime] = args.vcpkg / runtime
            files[archive] = args.vcpkg / archive
    for name in ["LICENSE", "NOTICE"]:
        files["licenses/TurboMedia-" + name + ".txt"] = args.source / name
    for source in files.values():
        if not source.is_file():
            parser.error(f"Missing dependency {source}")
    for name, source in files.items():
        dest = args.out / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, dest)
    marker.write_text(selection + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
