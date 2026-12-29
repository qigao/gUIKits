"""Run the Android callback contract on a connected device without installing an APK."""

import os
from pathlib import Path
import subprocess
import tempfile
from uuid import uuid4


def main():
    sdk = Path(os.environ["ANDROID_HOME"].strip('"'))
    platform = sdk / "platforms/android-36/android.jar"
    compiler = sdk / "build-tools/36.0.0/lib/d8.jar"
    adb = sdk / "platform-tools" / ("adb.exe" if os.name == "nt" else "adb")
    tests = Path(__file__).resolve().parent
    adapter = tests.parents[2] / "modules/mobile/android/java/org/guikits/mobile/BackGesture.java"
    api = subprocess.check_output([adb, "shell", "getprop", "ro.build.version.sdk"], text=True)
    if int(api.strip()) < 33:
        raise SystemExit("The dispatcher test requires Android 13 or newer.")

    with tempfile.TemporaryDirectory(prefix="guikits-back-") as tmp:
        work = Path(tmp)
        classes = work / "classes"
        classes.mkdir()
        archive = work / "back.jar"
        subprocess.run(["javac", "--release", "17", "-encoding", "UTF-8", "-cp", platform,
                        "-d", classes, adapter, tests / "SystemBackTest.java"], check=True)
        subprocess.run(["java", "-cp", compiler, "com.android.tools.r8.D8", "--min-api", "33",
                        "--lib", platform, "--output", archive, *classes.rglob("*.class")], check=True)
        remote = f"/data/local/tmp/guikits-back-{uuid4().hex}.jar"
        try:
            subprocess.run([adb, "push", archive, remote], check=True)
            subprocess.run([adb, "shell", f"CLASSPATH={remote}", "app_process", "/system/bin",
                            "org.guikits.patterns.SystemBackTest"], check=True)
        finally:
            subprocess.run([adb, "shell", "rm", "-f", remote], check=True)


if __name__ == "__main__":
    main()
