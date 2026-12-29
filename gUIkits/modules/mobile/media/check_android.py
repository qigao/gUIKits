"""Build and run opt-in media consumers on an explicitly selected Android arm64 device."""
import argparse
import os
from pathlib import Path
import subprocess
import uuid

ROOT = Path(__file__).resolve().parents[4]
CASES = {"none": (0, 0, 0, 0), "playback": (1, 0, 0, 0), "audio": (1, 1, 0, 0),
         "surface": (0, 0, 0, 0), "camera": (0, 0, 0, 0),
         "video": (0, 0, 1, 0), "rtc": (0, 0, 0, 1), "all": (1, 1, 1, 1)}


def run(*args, **kwargs):
    return subprocess.check_output(args, cwd=ROOT, text=True, **kwargs)


def check(args, case):
    out = args.out.resolve() / case
    env = os.environ.copy()
    env.pop("GUIKITS_TURBOMEDIA_ROOT", None)
    if case != "none":
        components = ("audio", "video", "rtc", "camera") if case == "all" else (case,)
        stage = [args.python, "-B", Path(__file__).parent.parent.resolve() / "voice/stage.py",
                 "--platform", "android", "--source", args.source.resolve(), "--out", out / "sdk"]
        for option in ("lib", "vcpkg", "rtc_runtime"):
            path = getattr(args, option)
            if path:
                stage.extend(["--" + option.replace("_", "-"), path.resolve()])
        for component in components:
            stage.extend(["--component", component])
        run(*stage)
        env["GUIKITS_TURBOMEDIA_ROOT"] = str(out / "sdk")
    target = "guikits_mobile_media_test"
    features = {"none": "", "surface": "video-surface",
                "all": "turbo-audio,turbo-video,turbo-rtc,turbo-camera"}.get(case, "turbo-" + case)
    build = out / "native"
    out.mkdir(parents=True, exist_ok=True)
    with (out / "build.log").open("w") as log:
        subprocess.run([args.python, ROOT / "tools/slate/with_options.py", "build", "--slate", args.slate,
                        "--preset", "android-ndk-arm64", "--features", features, "--tests", "--target", target,
                        "--build-dir", build], check=True, stdout=log, stderr=subprocess.STDOUT,
                       cwd=ROOT, env=env)
    program = build / "bin" / target
    (out / "result.txt").unlink(missing_ok=True)
    libraries = sorted((build / "lib").glob("*.so"))
    files = [program, args.cxx.resolve(), *libraries]
    needed = run(args.readelf, "--needed-libs", program)
    if case in ("none", "playback", "video", "surface"):
        if any(x in needed for x in ("camera2ndk", "mediandk", "turbo_media_rtc")):
            raise RuntimeError(f"{case} contains unexpected media dependencies")
    if case not in ("all", "rtc") and any("rtc" in lib.name for lib in libraries):
        raise RuntimeError("Unexpected RTC runtime")
    symbols = run(args.nm, "--defined-only", program)
    forbidden = []
    if case not in ("audio", "all"):
        forbidden.extend(("turbo_audio_codec_", "opus_encode"))
        if case != "camera":
            forbidden.append("audio_capture_create")
    if case == "surface":
        forbidden.append("video_device_create_capture")
    if case not in ("video", "all"):
        forbidden.append("turbo_video_codec_")
    if case not in ("audio", "all", "playback"):
        forbidden.append("playback_create")
    for name in forbidden:
        if name in symbols:
            raise RuntimeError(f"Unexpected {case} symbol {name}")

    adb = [args.adb, "-s", args.serial]
    remote = "/data/local/tmp/guikits-media-" + uuid.uuid4().hex
    arguments = []
    if case in ("rtc", "all"):
        ca = args.source.resolve() / "webrtc/tests/fixtures/tls/ivr-test-ca.pem"
        files.append(ca)
        arguments.append(remote + "/" + ca.name)
    run(*adb, "shell", "mkdir", remote)
    try:
        run(*adb, "push", *files, remote + "/")
        run(*adb, "shell", "chmod", "700", remote + "/" + target)
        result = run(*adb, "shell", "LD_LIBRARY_PATH=" + remote, remote + "/" + target, *arguments, timeout=25)
        flags = "PASS playback=%d voice=%d video=%d rtc=%d" % CASES[case]
        flags += " surface=%d camera=%d" % (case in ("surface", "camera", "all"), case in ("camera", "all"))
        if flags not in result.splitlines():
            raise RuntimeError(f"Expected {flags}, got {result}")
        (out / "result.txt").write_text(result + needed, encoding="utf-8")
        print(case, flags, flush=True)
    finally:
        run(*adb, "shell", "rm", "-f", *(remote + "/" + f.name for f in files))
        run(*adb, "shell", "rmdir", remote)


def main():
    import sys
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--case", action="append", choices=CASES)
    for name in ("lib", "vcpkg", "rtc-runtime", "out", "source", "cxx"):
        parser.add_argument("--" + name, type=Path, required=name in ("out", "source", "cxx"))
    for name, default in (("adb", "adb"), ("slate", "slate"), ("readelf", "llvm-readelf"),
                          ("nm", "llvm-nm"), ("python", sys.executable)):
        parser.add_argument("--" + name, default=default)
    args = parser.parse_args()
    if args.cxx.name != "libc++_shared.so":
        parser.error("--cxx must point to the target libc++_shared.so")
    for case in args.case or CASES:
        check(args, case)


if __name__ == "__main__":
    main()
