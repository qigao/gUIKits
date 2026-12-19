"""Run the isolated Pocket Notes instrumented APK on one explicitly selected device."""

import argparse
from pathlib import Path
import re
import subprocess

PACKAGE = "org.flexui.pocketnotes.soak"
RUNNER = "org.guikits.pocketnotes.LifecycleSoak"
APK = Path(__file__).resolve().parents[3] / (
    "build/android-notes/gradle/app/outputs/apk/soak/pocket-notes-soak.apk"
)


def run(*command, timeout=60):
    return subprocess.check_output(command, timeout=timeout, text=True,
                                   encoding="utf-8", errors="replace")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--cycles", type=int, default=30)
    parser.add_argument("--apk", type=Path, default=APK)
    parser.add_argument("--adb", default="adb")
    parser.add_argument("--aapt", default="aapt")
    args = parser.parse_args()
    if not 10 <= args.cycles <= 1_000_000:
        parser.error("expected 10 to 1000000 cycles")

    adb = (args.adb, "-s", args.serial)
    badging = run(args.aapt, "dump", "badging", args.apk)
    if not badging.startswith(f"package: name='{PACKAGE}' "):
        parser.error("expected a Pocket Notes soak APK")
    installed = run(*adb, "shell", "pm", "list", "packages", "-u", PACKAGE)
    if installed.strip():
        parser.error(f"{PACKAGE} already present or package query failed, leaving device unchanged")

    answer = run(*adb, "install", "--no-incremental", str(args.apk), timeout=120)
    if "Success" not in answer.splitlines():
        raise RuntimeError(answer)
    try:
        output = run(*adb, "shell", "am", "instrument", "-w", "-e", "cycles",
                     str(args.cycles), f"{PACKAGE}/{RUNNER}", timeout=90 + 5 * args.cycles)
        print(output, end="")
        # am can exit successfully on a test failure or a native crash.
        if (not re.search(rf"(?m)^INSTRUMENTATION_RESULT: completedCycles={args.cycles}$", output)
                or not re.search(r"(?m)^INSTRUMENTATION_CODE: -1$", output)):
            raise RuntimeError("lifecycle test did not complete")
    finally:
        removed = run(*adb, "uninstall", PACKAGE)
        if "Success" not in removed.splitlines():
            raise RuntimeError(removed)


if __name__ == "__main__":
    main()
