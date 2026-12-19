"""Offline checks for the Telemoji presentation capture."""

import csv
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from frame_timeline import analyze, match_frames
from measure_navigation import callback_stats, measure, read_presentations, read_swaps, swap_stats


class NavigationCaptureTest(unittest.TestCase):
    periodic = ("swap id=7 begin=11 canvas=13 enter=17 exit=1000017 cpu=77 "
                "queued=31 rendered=33 latched=45 displayed=1080000 periodic=1")
    slow = ("swap id=0 begin=22 canvas=24 enter=26 exit=13000026 cpu=-1 "
            "queued=0 rendered=-2 latched=-1 displayed=0 periodic=0")

    def run_capture(self, windows):
        def history(samples):
            return "".join(f"1 {stamp} 2\n" for stamp in samples)

        layer = "SurfaceView[org.flexui.telemoji.soak/foo](BLAST)#1"
        result = ("navigation=PASS motion=true firstBackNs=10 dragStartNs=15 "
                  "dragEndNs=90 dragInputNs=18 expiredInputNs=145 warm0Ns=138")
        with tempfile.TemporaryDirectory() as directory, patch("time.sleep"), \
                patch("subprocess.check_output", side_effect=["", layer, *map(history, windows)]), \
                patch("subprocess.Popen") as launch:
            proc = launch.return_value.__enter__.return_value
            proc.poll.side_effect = [None] * len(windows) + [0, 0]
            proc.returncode = 0
            proc.communicate.return_value = (result,)
            return measure(["adb"], 120, Path(directory), trials=1)

    def test_capture_gap_during_drag(self):
        with self.assertRaisesRegex(RuntimeError, "incomplete"):
            self.run_capture([[5, 20, 25], [35, 70, 100]])
        with self.assertRaisesRegex(RuntimeError, "incomplete"):
            self.run_capture([[20, 25, 70, 100]])

    def test_idle_capture_gap_only_invalidates_affected_probes(self):
        result = self.run_capture([[5, 20, 25], [25, 70, 100], [150, 160]])
        self.assertEqual(result["presented"], 3)
        self.assertEqual(result["dragResponseMs"], 2 / 1e6)
        self.assertIsNone(result["expiredResponseMs"])
        self.assertIsNone(result["warmMedianMs"])

    def test_callback_targets(self):
        data = (b"index,vsync_ns,input_ns,expected_ns\n"
                b"0,10,12,30\n1,20,24,40\n2,30,34,50\n3,40,44,70\n")
        stats = callback_stats(data, 4, 10, 12, 40)
        self.assertEqual(stats["longVsyncIntervals"], 0)
        self.assertEqual(stats["longTargetIntervals"], 1)
        older = data.replace(b",30\n", b",0\n")
        self.assertIsNone(callback_stats(older, 4, 10, 12, 40)["longTargetIntervals"])
        with self.assertRaisesRegex(RuntimeError, "stale"):
            callback_stats(data, 4, 10, 15, 40)

    def test_unique_display_matches(self):
        def frame(t):
            return SimpleNamespace(finish=t, begin_ns=t-1, token=t, target=t,
                                   pt="On-time Present", reason="None")

        stamps = [1_000_000, 9_000_000, 25_000_000, 33_000_000, 41_000_000]
        rows = [frame(t) for t in [1_001_000, 9_000_000, 17_000_000, 25_000_000,
                                   32_900_000, 33_100_000, 41_500_001]]
        matches = list(match_frames(stamps, rows))
        self.assertEqual(matches[0]["match_delta_ns"], 1000)
        self.assertEqual(matches[2]["intervening_display_frames"], 1)
        self.assertNotIn("display_token", matches[3])
        self.assertNotIn("display_token", matches[4])
        duplicate = list(match_frames([900_000, 1_100_000], rows))
        self.assertTrue(all("display_token" not in m for m in duplicate))

    def test_surface_history(self):
        history = "8333000\n1 0 3\n1 44 3\n1 9223372036854775807 3\n"
        self.assertEqual(list(read_presentations(history)), [44])

    def test_clock_change_invalidates_display_matches(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            (output / "presented.csv").write_text("actual_present_ns\n9000000\n", encoding="ascii")
            processor = SimpleNamespace(query=lambda _: [SimpleNamespace(delta=0),
                                                         SimpleNamespace(delta=600000)])
            with self.assertRaisesRegex(RuntimeError, "clock offset"):
                analyze(processor, output)
            self.assertFalse((output / "timeline.csv").exists())

    def test_present_latency_uses_only_confirmed_periodic_samples(self):
        samples = list(read_swaps(self.periodic, 10, 40, [1080000]))
        sample = samples[0]
        samples.extend([dict(sample, displayed_ns=2080000), dict(sample, periodic=0),
                        dict(sample, present_match=0), dict(sample, displayed_ns=1)])
        with tempfile.TemporaryDirectory() as directory:
            result = swap_stats(samples, Path(directory))
        self.assertEqual(result["swapToPresentSamples"], 2)
        self.assertAlmostEqual(result["swapToPresentMedianMs"], (1580000 - 17) / 1e6)
        self.assertAlmostEqual(result["swapToPresentP95Ms"], (2030000 - 17) / 1e6)

    def test_sample_selection(self):
        trace = "D gUIkitsFrames: " + self.periodic + "\n" + self.slow
        samples = list(read_swaps(trace, 10, 40, [1080000]))
        self.assertEqual(len(samples), 2)
        with tempfile.TemporaryDirectory() as directory:
            result = swap_stats(samples, Path(directory))
            self.assertEqual(result["swapPeriodic"], 1)
            self.assertEqual(result["swapMedianMs"], 1)
            self.assertEqual(result["sampledSwapMaxMs"], 13)
            self.assertEqual(result["renderToLatchSamples"], 1)
            self.assertEqual(result["renderToLatchMedianMs"], (45 - 33) / 1e6)
            self.assertEqual(result["swapToPresentSamples"], 1)
            self.assertEqual(result["swapToPresentMedianMs"], (1080000 - 17) / 1e6)
            self.assertIsNone(result["swapToPresentP95Ms"])
            self.assertEqual(result["swapPresentMatches"], 1)
            with (Path(directory) / "swaps.csv").open(encoding="ascii", newline="") as stream:
                rows = list(csv.DictReader(stream))
            self.assertEqual(rows[1]["rendered_ns"], "-2")
            self.assertEqual(rows[1]["latched_ns"], "-1")
            self.assertEqual(rows[1]["present_match"], "0")

    def test_reject_outside_window_or_invalid_order(self):
        self.assertFalse(list(read_swaps(self.periodic, 12, 25, [])))
        invalid = self.periodic.replace("enter=17", "enter=8")
        self.assertFalse(list(read_swaps(invalid, 1, 40, [])))

    def test_optional_timestamps(self):
        with tempfile.TemporaryDirectory() as directory:
            self.assertEqual(swap_stats([], Path(directory))["swapSamples"], 0)
            samples = list(read_swaps(self.slow, 1, 40, []))
            result = swap_stats(samples, Path(directory))
            self.assertIsNone(result["swapMedianMs"])
            self.assertIsNone(result["swapToPresentMedianMs"])
            self.assertIsNone(result["renderToLatchMedianMs"])
            self.assertEqual(result["swapPresentMatches"], 0)


if __name__ == "__main__":
    unittest.main()
