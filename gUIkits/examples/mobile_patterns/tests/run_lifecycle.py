"""Exercise the installed Pocket UI app. Set ANDROID_SERIAL for multiple devices."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import time


PACKAGE = "org.guikits.patterns"
ADB = Path(os.environ["ANDROID_HOME"]) / "platform-tools" / ("adb.exe" if os.name == "nt" else "adb")


def adb(*args):
    return subprocess.check_output([ADB, *args], encoding="utf-8", errors="replace", timeout=30).strip()


def wait_for(get, description, timeout=12):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        result = get()
        if result:
            return result
        time.sleep(.25)
    raise RuntimeError("Timed out waiting for " + description)


def log():
    return adb("logcat", "-d", "-s", "PocketUI:D", "*:S")


def event(pattern, previous, timeout=12):
    def latest():
        snapshot = log()
        tail = snapshot.split(previous.splitlines()[-1], 1)[-1] if previous else snapshot
        return re.search(pattern, tail)
    return wait_for(latest, pattern, timeout)


def start():
    adb("shell", "am", "start", "-W", "-a", "android.intent.action.MAIN",
        "-c", "android.intent.category.LAUNCHER", "-f", "0x10200000",
        "-n", PACKAGE + "/.PatternsActivity")
    wait_for(lambda: re.search(r"topResumedActivity=.*org\.guikits\.patterns/",
                               adb("shell", "dumpsys", "activity", "activities")), "foreground")
    return adb("shell", "pidof", PACKAGE)


def pause(key):
    prior = log()
    adb("shell", "input", "keyevent", key)
    return event(r"Paused, frames=(\d+)", prior).group(1)


def verify_resume(previous, frames, minimum=0):
    match = event(r"Resumed after (\d+) ms, motion 0 ms, prior frames=(\d+)", previous)
    if match.group(2) != frames or int(match.group(1)) < minimum:
        raise RuntimeError("Unexpected resume " + match.group())
    print(match.group(), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screen-off", type=int, default=0, metavar="SECONDS",
                        help="Turn the display off then wake it. Unlock the device manually.")
    parser.add_argument("--recreate", action="store_true",
                        help="Kill only the background test process and restore its task.")
    args = parser.parse_args()
    if "mKeyguardShowing=true" in adb("shell", "dumpsys", "activity", "activities"):
        raise SystemExit("Unlock the test device before running.")
    pid = start()
    time.sleep(2)
    frames = pause("KEYCODE_HOME")
    time.sleep(2)
    before = log()
    if start() != pid:
        raise RuntimeError("Process died during normal backgrounding")
    verify_resume(before, frames, 1800)

    pause("KEYCODE_HOME")
    time.sleep(1)
    before = log()
    adb("shell", "am", "send-trim-memory", PACKAGE, "BACKGROUND")
    event("Suspended graphics released", before)
    before = log()
    if start() != pid:
        raise RuntimeError("Trimming destroyed the app")
    verify_resume(before, "0")
    if args.recreate:
        pause("KEYCODE_HOME")
        time.sleep(1)
        before = log()
        adb("shell", "am", "kill", PACKAGE)
        wait_for(lambda: not subprocess.run([ADB, "shell", "pidof", PACKAGE],
                                            capture_output=True, timeout=10).stdout.strip(),
                 "background exit")
        if start() == pid:
            raise RuntimeError("Expected a new process")
        event("Restored saved view", before)
        verify_resume(before, "0")
        print("Restored task after process death", flush=True)
    if args.screen_off > 0:
        before = log()
        try:
            frames = pause("KEYCODE_SLEEP")
            time.sleep(args.screen_off)
        finally:
            adb("shell", "input", "keyevent", "KEYCODE_WAKEUP")
        print("Unlock the device if required", flush=True)
        event("Resumed after", before, 90)
        verify_resume(before, frames, args.screen_off * 1000)
    print("Pocket UI lifecycle passed")


if __name__ == "__main__":
    main()
