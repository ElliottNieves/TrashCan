"""Ticket retries keep the guest owner check, even after a host wake."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
C = ROOT / ".tools/mingw/bin/clang.exe"
with patch.object(sys, "path", [str(ROOT / "src"), *sys.path]):
    import hk_blocks as hk


class Ticket(unittest.TestCase):
    def test_require_reviewed_layout(self):
        for task in hk.EAST_IMAGES:
            with self.assertRaisesRegex(ValueError, "changed eastern"):
                hk.eastern_wait(task, "unrecognized")
            with self.assertRaisesRegex(ValueError, "ticket owner"):
                hk.ticket_wait("loc_00017ADC:\n", task, True)

    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_retry_keeps_read_and_comparison(self):
        source = r"""
typedef struct { unsigned short _u16[8]; } word;
typedef struct { word gpr[128]; unsigned reads, wakes; } spu_context;
static void hk_ticket_wait(spu_context *ctx){ctx->wakes++;}
"""
        calls = []
        for i, (task, pc, reg) in enumerate([("collide","119B4",30), ("integrate","173AC",30),
                                              ("collide","11DFC",36), ("integrate","17ADC",36)]):
            label = "loc_000" + pc
            loop = f"""
static int check{i}(unsigned failures){{
    spu_context storage={{0}}, *ctx=&storage;
{label}:
    ctx->gpr[{reg}]._u16[0]=ctx->reads++>=failures;
    if (ctx->gpr[{reg}]._u16[0] == 0) goto {label};
    return ctx->reads!=failures+1 || ctx->wakes!=(failures>=12? failures-11:0);
}}
"""
            with self.assertRaises(ValueError):
                hk.ticket_wait(loop + loop, task, reg==36)
            source += hk.ticket_wait(loop, task, reg==36)
            calls.append(f"check{i}(i)")
        source += "int main(void){for(unsigned i=0;i<128;i++) if(" + " || ".join(calls) + ")return 1;return 0;}"
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"ticket.c", Path(tmp)/"ticket.exe"
            src.write_text(source, encoding="utf-8")
            subprocess.run([C, "-O2", src, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=5)
