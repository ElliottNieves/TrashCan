"""Test the short PPU dispatch path with no game data or graphics device."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT / ".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(CXX.is_file(), "Requires kit compiler")
class Dispatch(unittest.TestCase):
    def test_callback_state(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "dispatch.cpp"
            source.write_text(FIXTURE, encoding="ascii")
            exe = source.with_suffix(".exe")
            subprocess.run([CXX, "-std=c++20", "-static", "-O2", "-I", ROOT / "src",
                            source, "-o", exe], check=True)
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("PPU_", "TP_", "PS3_", "BCTRL_", "FLOW_"))}
            subprocess.run([exe], env=env, check=True, timeout=5)
            for switch in ("PPU_TOCFIX", "BCTRL_RING", "PPU_RETWATCH", "PS3_CALLTRACE",
                           "PPU_CSCHECK", "PS3_ICALL_GATE", "TP_REFERENCE_ICALL"):
                with self.subTest(switch=switch):
                    subprocess.run([exe, "trace"], env={**env, switch: "1"}, check=True, timeout=5)


FIXTURE = r"""
#include <cassert>
#include <cstdlib>
#include <cstdint>
struct ppu_context { uint64_t ctr, toc; unsigned result; };
static ppu_context *g_active_ctx;
static int g_icall_target_set,g_dispatch_depth,g_vcall_sp,slow;
static uint32_t g_vcall_stk[128];
static void (*g_trampoline_fn)(void*);
using Fn=void(*)(ppu_context*);
static Fn ppu_lookup_icall(uint32_t);
#include "indirect.inc"

static void tp_dispatch_full(ppu_context*) { ++slow; }
static void tail(void* p) {
    auto ctx=static_cast<ppu_context*>(p);
    assert(!g_trampoline_fn && g_active_ctx==ctx && ctx->toc==18);
    assert(g_dispatch_depth==2 && g_vcall_sp==2);
    assert(g_vcall_stk[0]==8 && g_vcall_stk[1]==4);
    if(!ctx->result)g_trampoline_fn=tail;
    ctx->result++;
}
static void inner(ppu_context* ctx) {
    assert(g_dispatch_depth==2 && g_vcall_sp==2 && ctx->toc==17);
    ctx->toc++;g_trampoline_fn=tail;
}
static void outer(ppu_context* ctx) {
    assert(g_active_ctx==ctx && g_vcall_stk[0]==8 && g_dispatch_depth==1 && g_vcall_sp==1);
    ctx->ctr=4;
    ps3_indirect_call(ctx);
    assert(g_dispatch_depth==1 && g_vcall_sp==1 && ctx->result==2 && !g_trampoline_fn);
}
static void deep(ppu_context* ctx) {
    assert(g_vcall_sp==129 && g_dispatch_depth==4001);
    ++ctx->result;
}
static Fn ppu_lookup_icall(uint32_t addr){
    return addr==4?inner:addr==8?outer:addr==12?deep:nullptr;
}
int main(int argc,char**){
    ppu_context ctx{0x100000008ull,17,0};
    ps3_indirect_call(&ctx);
    if(argc>1){assert(slow==1 && ctx.result==0);return 0;}
    assert(!slow && !g_dispatch_depth && !g_vcall_sp && ctx.result==2);
    ctx.ctr=12;g_vcall_sp=128;g_dispatch_depth=4000;
    ps3_indirect_call(&ctx);
    assert(!slow && g_dispatch_depth==4000 && g_vcall_sp==128 && ctx.result==3);
    g_dispatch_depth=4001;ps3_indirect_call(&ctx);
    g_dispatch_depth=g_vcall_sp=0;
    g_icall_target_set=1;ps3_indirect_call(&ctx);
    assert(g_icall_target_set && ctx.ctr==12);
    g_icall_target_set=0;
    ctx.ctr=0;ps3_indirect_call(&ctx);
    ctx.ctr=0x30000100;ps3_indirect_call(&ctx);
    ctx.ctr=36;ps3_indirect_call(&ctx);
    assert(slow==5 && !g_dispatch_depth && !g_vcall_sp && ctx.result==3);
}
"""
