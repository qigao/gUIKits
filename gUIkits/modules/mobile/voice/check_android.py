"""Run the Opus/worker tests and silent playback on an explicit arm64 Android device."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import uuid

HERE = Path(__file__).resolve().parent
MEDIA = HERE.parents[1] / "media"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--clang", required=True, type=Path)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--runtime", required=True, type=Path,
                        help="Directory with the target libsalts.so and libc++_shared.so")
    parser.add_argument("--adb", default="adb")
    args = parser.parse_args()
    adb = [args.adb, "-s", args.serial]
    runtime = [args.runtime / name for name in ("libsalts.so", "libc++_shared.so")]
    compile_args = [args.clang, "--target=aarch64-linux-android26", "-std=c++17", "-O2",
                    "-I", HERE.parent / "include", "-I", HERE.parents[2] / "include",
                    "-I", args.sdk / "include", MEDIA / "playback.cpp", MEDIA / "audio.cpp",
                    HERE / "audio.cpp", HERE / "voice.cpp",
                    "-L", args.sdk / "lib", "-L", args.runtime]
    codecs = ["-lturbo_media_audio_codec", "-lopus"]
    remote = "/data/local/tmp/guikits-voice-" + uuid.uuid4().hex
    with tempfile.TemporaryDirectory() as tmp:
        tests = [Path(tmp) / name for name in ("test_voice", "test_playback")]
        subprocess.run([*compile_args, HERE / "test_voice.cpp", *codecs, "-o", tests[0]], check=True)
        subprocess.run([*compile_args, HERE / "test_playback.cpp", "-lturbo_media_capture_playback",
                        *codecs, "-lyuv", "-ljpeg", "-lsalts", "-lOpenSLES", "-lmediandk",
                        "-lcamera2ndk", "-landroid", "-llog", "-ldl", "-lm", "-o", tests[1]],
                       check=True)
        subprocess.run([*adb, "shell", "mkdir", remote], check=True)
        files = tests + runtime
        try:
            subprocess.run([*adb, "push", *files, remote + "/"], check=True)
            for test in tests:
                path = remote + "/" + test.name
                subprocess.run([*adb, "shell", "chmod", "700", path], check=True)
                subprocess.run([*adb, "shell", "LD_LIBRARY_PATH=" + remote, path],
                               timeout=20, check=True)
        finally:
            subprocess.run([*adb, "shell", "rm", "-f", *(remote + "/" + f.name for f in files)],
                           check=True)
            subprocess.run([*adb, "shell", "rmdir", remote], check=True)


if __name__ == "__main__":
    main()
