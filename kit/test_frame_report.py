"""Synthetic timing logs. No game data or graphics device required."""
import unittest

if __package__:
    from .frame_report import report
else:
    from frame_report import report


def present(flip, returned, status=0):
    return f"[tp-output] {flip} 0 0 0 0 {returned-1} {returned} {status}"


class FrameReportTests(unittest.TestCase):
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
