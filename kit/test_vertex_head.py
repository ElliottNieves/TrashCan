"""Guard and arithmetic coverage for the graphics worker's weight variants."""
from pathlib import Path
import re
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import hk_vertex_head
    import worker_codegen


class VertexHead(unittest.TestCase):
    def test_reject_unreviewed_boundaries(self):
        with self.assertRaisesRegex(ValueError, "boundaries"):
            hk_vertex_head.specialize("void fast_121D4(")
        with self.assertRaisesRegex(ValueError, "selector"):
            hk_vertex_head.specialize("void fast_121D4("+"tp_store("*4)

    @patch.object(sys, "path", [str(ROOT/"src"), *sys.path])
    def test_weight_dispatch_and_commit_order(self):
        path = next((ROOT/"build-probe/generated_spu").glob("spu_26c8*/spu_recomp.c"), None)
        if path is None:
            self.skipTest("No local worker translation")
        source = path.read_text(encoding="utf-8")
        for sse in (False, True):
            with self.subTest(sse=sse):
                code = worker_codegen.prepare(source, sse=sse)[1]

                def body(name):
                    return code.split("void "+name+"(", 1)[1].split("\n}", 1)[0]

                entry = body("fast_121D4")
                guard = entry[:entry.index("tp_begin_rz()")]
                self.assertIn("control_121D4(ctx);_mm_setcsr(csr);return;", guard)
                self.assertIn('getenv("TP_LEGACY_VERTEX_HEAD")', guard)
                for reg in hk_vertex_head.MASKS:
                    self.assertIn(f"ctx->gpr+{reg})", guard[:guard.index("!enabled")])
                self.assertLess(guard.index("!_mm_testz_si128(masks,masks)"),
                                guard.index("!_mm_testz_si128(high,high)"))
                for reg in (44, 45, 46, 71):
                    self.assertIn(f"ctx->gpr+{reg})", guard[:guard.index("__m128i high=")])
                self.assertIn("_mm_srli_si128(_mm_or_si128(w0,w1),8)", guard)
                self.assertIn("if(_mm_extract_epi32(high,1))tp_vh_four(ctx);", guard)
                self.assertIn("else tp_vh_three(ctx);", guard)
                original = body("baseline_121D4")
                tail = original[original.index("tp_store("):]
                for n, name in [(2, "fast_121D4"), (3, "tp_vh_three"), (4, "tp_vh_four")]:
                    fn = body(name)
                    prefix = fn[:fn.index("tp_store(")]
                    self.assertEqual(fn[fn.index("tp_store("):], tail)
                    self.assertNotRegex(prefix, r"ctx->gpr\[\d+\]\s*=")
                    self.assertIn("tp_havok_special(peak)", prefix)
                    self.assertRegex(prefix, r"_mm_setcsr\(prev\);\s*baseline_121D4\(ctx\);")
                    self.assertEqual(prefix.count("tp_havok_fm("), 12)
                    self.assertEqual(prefix.count("tp_havok_fma("), 12*n)
                    for reg in range(14, 22):
                        calls = re.findall(rf"tp_havok_fma\(&peaks\[\d\],v{reg},", prefix)
                        self.assertEqual(len(calls), 3 if n >= (4 if reg < 18 else 3) else 0)
