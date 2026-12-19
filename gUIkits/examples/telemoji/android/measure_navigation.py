"""Measure Telemoji NavigationTest with an installed soak APK and Android platform tools."""

import argparse
import csv
import json
from pathlib import Path
import re
import shlex
import statistics
import subprocess
import time


PACKAGE = "org.flexui.telemoji.soak"


def read_presentations(history):
    # Ignore the refresh-period header, unused slots and pending fences.
    for line in history.splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[1].isdigit():
            stamp = int(fields[1])
            if 0 < stamp < 2**62:
                yield stamp


def read_swaps(log, start, end, stamps):
    """Keep surface timestamps in ns, including negative EGL status codes."""
    actual = set(stamps)
    pattern = (r"swap id=(\d+) begin=(\d+) canvas=(\d+) enter=(\d+) exit=(\d+) cpu=(-?\d+) "
               r"queued=(-?\d+) rendered=(-?\d+) latched=(-?\d+) displayed=(-?\d+) periodic=([01])")
    for match in re.finditer(pattern, log):
        frame, begin, canvas, enter, exit_ns, cpu, queued, rendered, latched, displayed, periodic = (
            int(value) for value in match.groups())
        if not start <= begin <= end or not begin <= canvas <= enter <= exit_ns:
            continue
        yield {
            "id": frame, "periodic": periodic, "begin_ns": begin, "canvas_ns": canvas,
            "enter_ns": enter, "exit_ns": exit_ns, "cpu_ns": cpu, "queued_ns": queued,
            "rendered_ns": rendered, "latched_ns": latched, "displayed_ns": displayed,
            "canvas_ms": (canvas - begin) / 1e6, "swap_ms": (exit_ns - enter) / 1e6,
            "present_match": int(displayed > 0 and displayed in actual),
        }


def swap_stats(samples, output):
    if not samples:
        return {"swapSamples": 0}
    with (output / "swaps.csv").open("w", encoding="ascii", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=samples[0].keys())
        writer.writeheader()
        writer.writerows(samples)
    # Slow calls are captured in addition to periodic samples. Pooling
    # both would overstate ordinary swap cost.
    periodic = [s["swap_ms"] for s in samples if s["periodic"]]
    # The swap call can return well before a buffered frame is displayed.
    # Use the same EGL frame ID and a confirmed layer timestamp for this span.
    confirmed = [s for s in samples if s["periodic"] and s["present_match"]
                 and s["displayed_ns"] >= s["enter_ns"]]
    to_present = [(s["displayed_ns"] - s["enter_ns"]) / 1e6 for s in confirmed]
    to_latch = [(s["latched_ns"] - s["rendered_ns"]) / 1e6 for s in confirmed
                if s["enter_ns"] <= s["rendered_ns"] <= s["latched_ns"] <= s["displayed_ns"]]
    return {
        "renderToLatchSamples": len(to_latch),
        "renderToLatchMedianMs": statistics.median(to_latch) if to_latch else None,
        "swapToPresentSamples": len(to_present),
        "swapToPresentMedianMs": statistics.median(to_present) if to_present else None,
        "swapToPresentP95Ms": (statistics.quantiles(to_present, n=20, method="inclusive")[-1]
                               if len(to_present) >= 2 else None),
        "swapSamples": len(samples),
        "swapPeriodic": len(periodic),
        "swapMedianMs": statistics.median(periodic) if periodic else None,
        "sampledSwapMaxMs": max(s["swap_ms"] for s in samples),
        "swapPresentMatches": sum(s["present_match"] for s in samples),
    }


def long_intervals(stamps):
    intervals = [b - a for a, b in zip(stamps, stamps[1:])]
    threshold = 1.5 * statistics.median(intervals)
    return sum(interval > threshold for interval in intervals)


def callback_stats(data, frames, start, first_input, end):
    rows = list(csv.DictReader(data.decode("ascii").splitlines()))
    inputs = [int(row["input_ns"]) for row in rows]
    vsyncs = [int(row["vsync_ns"]) for row in rows]
    targets = [int(row["expected_ns"]) for row in rows]
    if (len(rows) != frames or any(int(row["index"]) != i for i, row in enumerate(rows))
            or vsyncs[0] != start or inputs[0] != first_input or vsyncs[-1] != end
            or any(b <= a for a, b in zip(inputs, inputs[1:]))):
        raise RuntimeError("Incomplete or stale callback history")
    return {
        "callbackCount": len(rows),
        "longVsyncIntervals": long_intervals(vsyncs),
        "longTargetIntervals": long_intervals(targets) if min(targets) > 0 else None,
    }


def measure(adb, frames, output, trials=0):
    def shell(command):
        return subprocess.check_output([*adb, "shell", command], text=True, timeout=10)

    # The layer name carries a new numeric suffix on each Activity launch.
    def layers():
        for line in shell("dumpsys SurfaceFlinger --list").splitlines():
            if f"SurfaceView[{PACKAGE}/" in line and "(BLAST)" in line:
                yield line.split("{", 1)[-1].split(" parentId=")[0].strip()

    before = set(layers())
    command = [*adb, "shell", "am", "instrument", "-w", "-e", "dragFrames", str(frames),
               "-e", "warmTrials", str(trials), PACKAGE + "/org.guikits.telemoji.NavigationTest"]
    layer = None
    presented = set()
    gaps_in_capture = []
    latest = None
    deadline = time.monotonic() + 40 + frames / 10 + trials
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as test:
        try:
            while test.poll() is None:
                if time.monotonic() > deadline:
                    raise TimeoutError("NavigationTest did not finish")
                if layer is None:
                    layer = next((name for name in layers() if name not in before), None)
                if layer:
                    history = shell("dumpsys SurfaceFlinger --latency " + shlex.quote(layer))
                    current = set(read_presentations(history))
                    if current:
                        # A long frame still leaves older timestamps in the ring.
                        # Losing all overlap means the host may have missed frames.
                        if latest is not None and min(current) > latest:
                            gaps_in_capture.append((latest, min(current)))
                        latest = max(current)
                        presented.update(current)
                time.sleep(0.125)
            log = test.communicate()[0]
        finally:
            if test.poll() is None:
                test.kill()

    (output / "instrumentation.txt").write_text(log, encoding="utf-8")
    stamps = sorted(presented)
    (output / "all.csv").write_text("".join(f"{v}\n" for v in stamps), encoding="ascii")
    if test.returncode or "navigation=PASS" not in log or "motion=true" not in log:
        raise RuntimeError("Expected a successful run with animations enabled.\n" + log)
    values = {key: int(value) for key, value in re.findall(r"(\w+Ns)=(\d+)", log)}
    start, end = values["dragStartNs"], values["dragEndNs"]
    # SurfaceFlinger can age out idle frames while we wait for eviction.
    # Reject an incomplete drag. Validate the separate latency probes below.
    if (not stamps or stamps[0] > start or stamps[-1] < end or
            any(b > start and a < end for a, b in gaps_in_capture)):
        (output / "capture-failure.json").write_text(
            json.dumps({"nonOverlappingWindowsNs": gaps_in_capture, "firstSampleNs": min(stamps, default=None)},
                       indent=2), encoding="utf-8")
        raise RuntimeError("SurfaceFlinger history was incomplete. Retry with an idle host over USB.")
    drag = [v for v in stamps if start <= v <= end]
    if len(drag) < 3:
        raise RuntimeError("No usable SurfaceFlinger history. Check device support and permissions.")
    (output / "presented.csv").write_text(
        "actual_present_ns\n" + "".join(f"{v}\n" for v in drag), encoding="ascii")

    def response(key):
        mark = values[key]
        first = next((v for v in stamps if v >= mark), None)
        if first is None or mark < stamps[0] or any(a < mark <= b for a, b in gaps_in_capture):
            return None
        return (first - mark) / 1e6

    gaps = [(right - left) / 1e6 for left, right in zip(drag, drag[1:])]
    percentiles = statistics.quantiles(gaps, n=100)
    warm = [response(f"warm{i}Ns") for i in range(trials)]
    callback_count = re.search(r"callbackCount=(\d+)", log)
    callbacks = {}
    if callback_count:
        data = subprocess.check_output([*adb, "exec-out", "run-as", PACKAGE, "cat",
                                        "files/callbacks.csv"], timeout=10)
        if int(callback_count[1]) != frames:
            raise RuntimeError("Incomplete callback history")
        callbacks = callback_stats(data, frames, start, values["dragInputNs"], end)
        (output / "callbacks.csv").write_bytes(data)
    profile = re.search(r"profilePid=(\d+)", log)
    stats = {}
    if profile:
        try:
            trace = shell(f"logcat -d --pid={profile[1]} -s gUIkitsFrames:D")
        except subprocess.SubprocessError as error:
            # SurfaceFlinger remains usable even when logcat is restricted.
            stats = {"swapSamples": 0, "swapLogError": str(error)}
        else:
            stats = swap_stats(list(read_swaps(trace, start, end, stamps)), output)
    return {
        **stats, **callbacks,
        "longPresentIntervals": long_intervals(drag),
        "warmResponsesMs": warm,
        "warmMedianMs": statistics.median(warm) if warm and None not in warm else None,
        "layer": layer, "inputStart": start, "inputEnd": end,
        "updates": frames, "presented": len(drag),
        "windowFps": len(drag) * 1e9 / (end - start),
        "fps": len(gaps) * 1e9 / (drag[-1] - drag[0]),
        "p50": statistics.median(gaps), "p95": percentiles[94],
        "p99": percentiles[98], "max": max(gaps),
        "firstBackMs": response("firstBackNs"),
        "dragResponseMs": response("dragInputNs"),
        "expiredResponseMs": response("expiredInputNs"),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True, help="Device serial from adb devices")
    parser.add_argument("--adb", default="adb")
    parser.add_argument("--frames", type=int, default=720)
    parser.add_argument("--warm-trials", type=int, default=0, help="Repeated half drags after cancellation")
    parser.add_argument("--out", type=Path, required=True, help="New directory for this run")
    parser.add_argument("--frame-timeline", action="store_true",
                        help="Match layer presentations to Perfetto display frames")
    args = parser.parse_args()
    if not 120 <= args.frames <= 3600:
        parser.error("--frames must be between 120 and 3600")
    if not 0 <= args.warm_trials <= 50:
        parser.error("--warm-trials must be between 0 and 50")
    args.out.mkdir(parents=True, exist_ok=False)
    adb = [args.adb, "-s", args.serial]
    if args.frame_timeline:
        from frame_timeline import capture
        result = capture(adb, args.frames, args.out, args.warm_trials, measure)
    else:
        result = measure(adb, args.frames, args.out, args.warm_trials)
    summary = json.dumps(result, indent=2)
    (args.out / "drag.json").write_text(summary + "\n", encoding="utf-8")
    print(summary)


if __name__ == "__main__":
    main()
