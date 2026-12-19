"""Local, opt-in display frame analysis for measure_navigation.py."""

from bisect import bisect_left, bisect_right
import csv
from pathlib import Path
import shlex
import statistics
import subprocess
import tempfile
import time
import uuid


def capture(adb, frames, output, trials, measure):
    """Stream only FrameTimeline to temporary storage. Stop our own session."""
    try:
        from perfetto.trace_processor import TraceProcessor
    except ImportError as error:
        raise RuntimeError("--frame-timeline needs the perfetto Python package") from error
    timeout_s = 50 + frames / 10 + trials
    trigger = "telemoji_" + uuid.uuid4().hex
    config = (
        'buffers { size_kb: 16384 fill_policy: RING_BUFFER } '
        'data_sources { config { name: "android.surfaceflinger.frametimeline" } } '
        'trigger_config { trigger_mode: STOP_TRACING '
        f'trigger_timeout_ms: {int(timeout_s * 1000)} '
        f'triggers {{ name: "{trigger}" stop_delay_ms: 0 }} }}')
    command = f"echo {shlex.quote(config)} | perfetto --txt -c - -o - 2>/dev/null"
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "frames.pftrace"
        with path.open("wb") as stream, subprocess.Popen(
                [*adb, "exec-out", command], stdout=stream) as session:
            try:
                time.sleep(0.6)
                if session.poll() is not None:
                    raise RuntimeError("Could not start Perfetto FrameTimeline")
                result = measure(adb, frames, output, trials)
            finally:
                if session.poll() is None:
                    try:
                        subprocess.run([*adb, "shell", "trigger_perfetto", trigger],
                                       check=True, timeout=10, stdout=subprocess.DEVNULL)
                        session.wait(timeout=15)
                    finally:
                        if session.poll() is None:
                            session.kill()

        if session.returncode or not path.stat().st_size:
            raise RuntimeError("FrameTimeline returned no data. Check device support.")
        with TraceProcessor(trace=str(path)) as processor:
            result.update(analyze(processor, output))
    return result


MATCH_NS = 500_000


def match_frames(stamps, rows):
    """Require one unique display end timestamp per matched presentation."""
    ends = [row.finish for row in rows]
    previous = None
    for i, stamp in enumerate(stamps):
        lo = bisect_left(ends, stamp - MATCH_NS)
        hi = bisect_right(ends, stamp + MATCH_NS)
        entry = {"present_ns": stamp, "interval_ns": stamp - stamps[i-1] if i else None}
        if (hi == lo + 1 and
                (not i or ends[lo] - stamps[i-1] > MATCH_NS) and
                (i + 1 == len(stamps) or stamps[i+1] - ends[lo] > MATCH_NS)):
            row = rows[lo]
            entry.update(display_token=row.token, display_start_ns=row.begin_ns,
                         display_end_ns=row.finish, display_expected_ns=row.target,
                         match_delta_ns=row.finish - stamp, present_type=row.pt,
                         jank_type=row.reason,
                         intervening_display_frames=lo - previous - 1 if previous is not None else None)
            previous = lo
        else:
            previous = None
        yield entry


def analyze(processor, output):
    with (output / "presented.csv").open(encoding="ascii", newline="") as stream:
        stamps = [int(row["actual_present_ns"]) for row in csv.DictReader(stream)]
    offsets = [r.delta for r in processor.query(
        "SELECT ts - clock_value AS delta FROM clock_snapshot WHERE clock_name='MONOTONIC'")]
    if not offsets or max(offsets) - min(offsets) > MATCH_NS:
        raise RuntimeError("Missing or unstable MONOTONIC clock offset in FrameTimeline")
    offset = round(statistics.median(offsets))
    # SurfaceView timestamps describe layer presents. Only match display
    # slices here. Surface transaction tokens are not buffer identifiers.
    rows = list(processor.query(f"""
        SELECT a.display_frame_token AS token, a.ts - {offset} AS begin_ns,
               a.ts + a.dur - {offset} AS finish, a.present_type AS pt,
               a.jank_type AS reason, e.ts + e.dur - {offset} AS target
        FROM actual_frame_timeline_slice a
        LEFT JOIN expected_frame_timeline_slice e
          ON e.display_frame_token = a.display_frame_token AND e.upid = a.upid
         AND e.surface_frame_token IS NULL
        WHERE a.surface_frame_token IS NULL AND a.dur > 0
          AND a.ts + a.dur BETWEEN {offset + stamps[0] - MATCH_NS}
                               AND {offset + stamps[-1] + MATCH_NS}
        ORDER BY finish
    """))
    records = list(match_frames(stamps, rows))
    matched = [r for r in records if "display_token" in r]
    if not matched:
        raise RuntimeError("No unique FrameTimeline display matches. Check device support.")
    with (output / "timeline.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=matched[0].keys())
        writer.writeheader()
        writer.writerows(records)
    return {
        "timelineMatches": len(matched),
        "timelineUnmatched": len(records) - len(matched),
        "maxAlignmentErrorNs": max(abs(r["match_delta_ns"]) for r in matched),
        "displayOnTime": sum(r["present_type"] == "On-time Present" for r in matched),
        "displayJankCount": sum(r["jank_type"] not in (None, "", "None") for r in matched),
    }
