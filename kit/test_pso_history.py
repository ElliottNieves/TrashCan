"""Synthetic renderer records only. No installed caches or game data."""
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
HISTORY = ROOT / ("launcher" if (ROOT/"launcher/pso_history.py").exists() else "probe")
if not (HISTORY/"pso_history.py").is_file():
    raise unittest.SkipTest("Run setup first to extract the embedded history script")
with patch.object(sys, "path", [str(HISTORY), str(ROOT/"src"), *sys.path]):
    import pso_history as history
    import pso_plan
    from pso_warm import check, pack, read_bank


def recipe(n):
    state = [0] * 32
    state[19] = 1
    body = struct.pack("<QQ4I32I", n, 2, 12, 16, 1, 1, *state)
    return struct.pack("<Q", check(body)) + body


def line(n):
    row = recipe(n)
    return b"[tp-pso-record] v1 5 6 %016x %s\n" % (
        int.from_bytes(row[:8], "little"), row[8:].hex().encode())


class PipelineHistory(unittest.TestCase):
    def test_startup_plan_is_numeric_and_deterministic(self):
        plan=pso_plan.render([recipe(7),recipe(5),recipe(7)])
        self.assertEqual(plan,pso_plan.render([recipe(5),recipe(7)]))
        self.assertEqual(plan.count("0x0000000000000007ull"),1)
        with self.assertRaises(ValueError):
            pso_plan.render([recipe(7)[:-1]])
        limits = (ROOT/"src/pso_limits.h").read_text(encoding="ascii")
        self.assertIn(f"#define TP_PSO_PLAN_LIMIT {pso_plan.PLAN_LIMIT}\n",limits)
        self.assertIn(f"#define TP_PSO_LIMIT {history.LIMIT}\n",limits)
        full = [recipe(i) for i in range(pso_plan.PLAN_LIMIT)]
        self.assertEqual(pso_plan.render(full).count("ull,"),2*len(full))
        with self.assertRaises(ValueError):
            pso_plan.render(full+[recipe(len(full))])
        with self.assertRaises(ValueError):
            payload=bytearray(recipe(5)[8:])
            payload[32]=1
            pso_plan.render([struct.pack("<Q",check(payload))+payload])

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.local = Path(tmp.name)

    def log(self, edition, number, content, settings=b"pid=1 result=interactive\n"):
        run = self.local/edition/"run"
        run.mkdir(parents=True, exist_ok=True)
        path = run/f"20261230-112233-{number:03}.err"
        path.write_bytes(content)
        path.with_suffix(".settings").write_bytes(settings)
        return path

    def test_each_base_learns_only_its_own_history_and_shared_manual_bank(self):
        (self.local/"play-pipelines.bin").write_bytes(pack([recipe(10)]))
        us = self.local/"learned-pipelines.bin"
        us.write_bytes(pack([recipe(11)]))
        for i, title in enumerate(history.EDITIONS):
            self.log(title, 1, line(i) + line(i) + line(10))
        for i, title in enumerate(history.EDITIONS[1:], 1):
            self.assertEqual(history.update(self.local, title), 2)
            self.assertEqual(read_bank(self.local/f"learned-pipelines-{title}.bin"),
                             [recipe(10), recipe(i)])
        self.assertEqual(read_bank(us), [recipe(11)])
        self.assertEqual(history.update(self.local), 3)
        self.assertEqual(read_bank(us), [recipe(10), recipe(11), recipe(0)])
        with self.assertRaises(ValueError):
            history.update(self.local, "../other")

    def test_recent_interactive_valid_records_only(self):
        title = history.EDITIONS[1]
        self.log(title, 1, line(1))
        self.log(title, 2, line(2), b"pid=1 result=interactive-other")
        self.log(title, 3, line(3), b"x" * 65536 + b" result=interactive")
        invalid = line(4)[:-2] + b"f\n"
        self.log(title, 4, invalid + line(5).replace(b"\n", b"\r\n") + line(6)[:-1],
                 "pid=1 result=interactive\r\n".encode("utf-16"))
        self.assertEqual(history.update(self.local, title), 1)
        self.assertEqual(read_bank(self.local/f"learned-pipelines-{title}.bin"), [recipe(5)])

    def test_block_boundaries_scan_limit_and_long_lines(self):
        data = b"x" * 4096 + line(1) + line(2) + line(3) + line(4)
        with patch.object(history, "BLOCK_BYTES", 41), patch.object(
                history, "SCAN_BYTES", len(data) - 1):
            stream = io.BytesIO(data)
            self.assertEqual(list(history.recipe_lines(stream)),
                             [line(2).rstrip(), line(3).rstrip()])
            self.assertEqual(stream.tell(), len(data) - 1)

    def test_manual_only_and_unchanged_bank_are_not_rewritten(self):
        (self.local/"play-pipelines.bin").write_bytes(pack([recipe(1)]))
        self.assertEqual(history.update(self.local), 1)
        self.assertFalse((self.local/"learned-pipelines.bin").exists())
        self.log(history.US, 1, line(2))
        self.assertEqual(history.update(self.local), 2)
        with patch.object(history, "pack", side_effect=AssertionError("Unexpected rewrite")):
            self.assertEqual(history.update(self.local), 2)

    def test_limit_prioritises_manual_previous_then_newest_logs(self):
        title = history.EDITIONS[2]
        dest = self.local/f"learned-pipelines-{title}.bin"
        (self.local/"play-pipelines.bin").write_bytes(pack([recipe(1)]))
        dest.write_bytes(pack([recipe(2)]))
        self.log(title, 1, line(3))
        self.log(title, 2, line(4) + line(5))
        with patch.object(history, "LIMIT", 3):
            self.assertEqual(history.update(self.local, title), 3)
        self.assertEqual(read_bank(dest), [recipe(1), recipe(2), recipe(4)])
