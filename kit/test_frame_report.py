"""Synthetic timing logs. No game data or graphics device required."""
import json
import os
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .frame_report import newest_play_log, play_report, report
else:
    from frame_report import newest_play_log, play_report, report


def present(flip, returned, status=0):
    return f"[tp-output] {flip} 0 0 0 0 {returned-1} {returned} {status}"


class FrameReportTests(unittest.TestCase):
    def test_local_play_records(self):
        where = "id=21 stage=0 menu_hz=30 settings=1 aa=4 target=60"
        lines = [
            "unrelated device name",
            "[tp-prep] begin lanes=2",
            "[tp-prep] loaded=117 compiled=0 ready=117 failed=0 ms=234.500",
            "[tp-pso] recipes=99 ready=77 ms=24.000 aliases=19 skipped=0 failed=0 unavailable=3",
            f"[tp-slow] {where} fps=24.10 source_hz=12.05 peak_ms=58.00 late_source=3/24 "
            "display_work_ms=2.25 present_ms=1.12 vram_mib=4567 budget_mib=7890",
            "[tp-gap] id=broken",
            f"[tp-gap] {where} gap_ms=50.00 source_wait_ms=10 display_work_ms=1 present_ms=1 private",
            f"[tp-gap] {where} gap_ms=50.00 source_wait_ms=10 display_work_ms=1 present_ms=private",
        ]
        lines.extend(f"[tp-gap] {where} gap_ms={n}.00 source_wait_ms=3.00 "
                     "display_work_ms=1.00 present_ms=0.23" for n in range(50,58))
        result = play_report(lines)
        self.assertEqual(result["malformed_records"], 3)
        self.assertEqual(result["startup_shaders"]["loaded"], 117)
        self.assertEqual(result["startup_pipelines"]["aliases"], 19)
        self.assertEqual(result["lowest_rates"][0]["late_source"], 3)
        self.assertEqual(result["lowest_rates"][0]["frames"], 24)
        self.assertEqual(result["gap_reports"], 8)
        self.assertEqual(result["last_gap"]["gap_ms"], 57)
        self.assertEqual(result["last_slowdown"]["fps"], 24.1)
        self.assertEqual([g["gap_ms"] for g in result["largest_gaps"]], list(range(57,52,-1)))
        self.assertNotIn("private", json.dumps(result))
        self.assertNotIn("device", json.dumps(result))
        self.assertIsNone(play_report([])["startup_shaders"])

    def test_default_session_skips_other_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaises(ValueError):
                newest_play_log(root)
            for i, (title, filename) in enumerate([
                ("NPJA00042", "20270101-120000-123.err"),
                ("NPUA80247", "20270101-120002-003.err"),
                ("NPUA80247", "unrelated.err"),
                ("private", "20270101-160002-003.err"),
            ]):
                f = root/title/"run"/filename
                f.parent.mkdir(exist_ok=True, parents=True)
                f.touch()
                os.utime(f, (1700000000+i,)*2)
            self.assertEqual(newest_play_log(root).name, "20270101-120002-003.err")

    def test_multiple_presents_and_duplicate_host_records(self):
        lines = [
            "[tp-guest] 7 1 6000", "[tp-shader] 0 0 pipeline 0.3 00000000",
            present(6, 50), present(7, 100), present(7, 200),
            "[tp-host] 8 1 2 3 800 11", "[tp-host] 8 1 2 3 4 50",
            "[tp-shader] 8 9 xps 1.0 00000000", present(8, 400), present(9, 999),
        ]
        stats = report(lines, 7, 9)
        self.assertEqual(stats["fps"], 40)
        self.assertEqual(stats["intervals"], 2)
        self.assertEqual(stats["shader_events_after_flip_zero"], 1)
        worst = stats["longest_intervals"][0]
        self.assertEqual(worst["flip"], 8)
        self.assertEqual(worst["max_fifo_wait_ms"], 133.333)
        self.assertEqual(worst["paired_drain_ms"], 1.833)
        self.assertEqual(worst["shader_events_same_flip"], 1)
        self.assertEqual(worst["present_ms"], 0.167)

    def test_no_intervals_across_failed_or_truncated_records(self):
        lines = [present(1, 10), present(2, 20, 1), present(3, 1000),
                 "[tp-output] 4 0", present(5, 3000), present(6, 3010)]
        stats = report(lines, hz=1000)
        self.assertEqual(stats["fps"], 100)
        self.assertEqual(stats["intervals"], 1)
        self.assertEqual(stats["non_ok_presents"], 1)
        self.assertEqual(stats["malformed_records"], 1)
        self.assertIsNone(stats["shader_events_after_flip_zero"])

    def test_reject_invalid_timebase_and_combined_runs(self):
        lines = [present(5, 10), present(6, 11)]
        with self.assertRaises(ValueError):
            report(lines)
        with self.assertRaises(ValueError):
            report(["[tp-guest] 5 10 6000", *lines], hz=1000)
        with self.assertRaises(RuntimeError):
            report(lines + [present(1, 99)], hz=1000)

    def test_streaks_across_late_clock_record_and_failed_present(self):
        lines = [present(0, 10), present(1, 20), present(2, 45),
                 "[tp-guest] 4 50 1000", present(3, 72), present(4, 73, 1),
                 present(5, 100), present(6, 128)]
        stats = report(lines)
        self.assertEqual(stats["long_intervals"], 3)
        self.assertEqual(stats["longest_run"], 2)
        self.assertEqual(report(lines, target=30)["long_intervals"], 0)
