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
    def test_empty_ack_only_in_reviewed_tasks(self):
        code = r"""
#include <stdint.h>
typedef struct { uint32_t _u32[4]; } u128;
typedef struct {
    uint32_t image_id,event_mask,event_status,resv_ea,resv_valid;
} spu_context;
static unsigned locked,empty,yields;
#define HK_RETRY_YIELD() ((void)++yields)
#define HK_RETRY_PAUSE() ((void)0)
#define SPU_EVENT_CLEAR(ctx,mask) ((void)++empty)
#define SPU_WrEventAck 1
static void spu_wrch(spu_context* ctx,unsigned ch,u128 arg){++locked;}
#include "hk_retry.h"
int main(void) {
    const unsigned ids[]={281619384,298404646,447044336,408817562,0};
    hk_empty_mode=hk_retry_mode=1;
    for(unsigned i=0;i<5;i++){
        spu_context ctx={ids[i],0x400,0,128,1};
        u128 word={{0,1,2,3}};
        locked=empty=yields=0;
        for(int j=0;j<64;j++)hk_ack(&ctx,word);
        int selected=i==FIRST || i==FIRST+1;
        if(empty!=(selected?64:0) || empty+locked!=64 || yields!=selected)return 1;
        word._u32[0]=1;
        hk_ack(&ctx,word);
        if(locked!=(selected?1:65))return 2;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"ack.c", Path(tmp)/"ack.exe"
            src.write_text(code, encoding="utf-8")
            for flags in (["-DFIRST=0"], ["-DFIRST=2","-DHK_EASTERN_TASK"]):
                subprocess.run([C, "-O2", "-fms-extensions", *flags, "-I", ROOT/"src",
                                src, "-o", exe], check=True)
                subprocess.run([exe], check=True, timeout=5)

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
