"""Offline report tests. No network or personal logs."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

if __package__:
    from . import report_issue as report
else:
    import report_issue as report


class ReportTest(unittest.TestCase):
    def test_small_recent_gap_survives_large_loading_gaps(self):
        worst = [{"id": i} for i in range(5)]
        latest = {"id": 18}
        self.assertEqual(report.recent_and_worst(latest, worst), [latest, *worst[:2]])
        self.assertEqual(report.recent_and_worst(worst[0], worst), worst[:3])
        self.assertEqual(report.recent_and_worst(None, []), [])

    def test_active_pid_only_and_no_raw_data(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, {
                "TP_BUILD_EDITION":"NPJA00042", "TP_GAME_ASSETS":"NPEA00122",
                "TP_ART_PACK":r"C:\private", "PS3_LANG":"ja"}), patch.object(
                report, "hardware", return_value="Windows 10 / CPU unknown / GPU unknown"):
            root = Path(temp)
            (root/"revision.txt").write_text("0.7.0-dev.27\nprivate\n" + "a"*40)
            folder = root/".local"/"NPJA00042"/"run"
            folder.mkdir(parents=True)
            for pid, count in [(123,4),(456,7)]:
                f = folder/f"20270101-090300-{pid}.settings"
                f.write_text(f"private\npid={pid} result=interactive\n", encoding="utf-16")
                f.with_suffix(".err").write_text(
                    f"[tp-prep] loaded={count} compiled=0 ready=4 failed=0 ms=0.5\n"
                    "[d3d-fail] private raw text\n[tp-gap] id=1 stage=3 menu_hz=0 settings=0 aa=4 target=60 "
                    "gap_ms=90.23 source_wait_ms=80.25 display_work_ms=2.3 present_ms=1.2\n")
            snap="3840,2160,60,4,1,1,0,3,3,450,593,300,195"
            log=report.preview("123",snap,root)
            self.assertIn("Build 0.7.0-dev.27 aaaaaaaaaa",log)
            self.assertIn("Peak ms 19.5",log)
            self.assertIn("Enhanced 1 / Cheats 1100000",log)
            self.assertIn("Shaders loaded 4",log)
            self.assertIn("Gap frame 1",log)
            self.assertIn("Errors device 1",log)
            self.assertNotIn("private",log)
            self.assertNotIn("Shaders",report.preview("23",snap,root))
            with self.assertRaises(ValueError):
                report.preview("123",snap+",1",root)
            self.assertEqual(report.model(r"AMD Ryzen C:\private"),"unknown")

    @patch.object(report.http.client, "HTTPSConnection")
    def test_optional_note_and_receipt(self, https):
        data = dict(category="performance",note="",diagnostics="A\nB")
        conn = https.return_value
        response = conn.getresponse.return_value
        response.status=202
        response.read.return_value=b'{"queued":true,"id":"012345678901234567890123"}'
        code, text = report.send(data.copy())
        self.assertEqual(code,0)
        self.assertIn("01234567",text)
        https.assert_called_once_with(report.HOST,timeout=8)
        args=conn.request.call_args.args
        self.assertEqual(args[:2],("POST","/v1/reports"))
        self.assertEqual(json.loads(args[2]),data)
        conn.close.assert_called_once()
        for status in (301,400,403,429,503):
            response.status=status
            self.assertEqual(report.send(data.copy())[0],1)
        response.status=202
        response.read.return_value=b'{"queued":true,"id":"not-a-receipt"}'
        self.assertEqual(report.send(data.copy())[0],1)

    @patch.object(report.http.client, "HTTPSConnection")
    def test_no_requests_on_private_note(self, https):
        for note in ("example@example.org",r"C:\Users\private", "https://example.com", "github_pat_example"):
            self.assertEqual(report.send(dict(category="bug",note=note,diagnostics="a"))[0],1)
        https.assert_not_called()
