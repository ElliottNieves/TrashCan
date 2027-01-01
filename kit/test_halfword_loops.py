"""Check raw VM loop guards and exercise the emitted code without game data."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT/".tools/mingw/bin/clang++.exe"
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import ppu_halfword


class HalfwordLoops(unittest.TestCase):
    def test_reviewed_loops_and_helpers(self):
        folders = list((ROOT/".local").glob("NP*/generated"))
        if not folders:
            self.skipTest("No local translation")
        for folder in folders:
            with self.subTest(base=folder.parent.name):
                source = (folder/"ppu_recomp_042.cpp").read_text(encoding="utf-8")
                header = (folder/"ppu_recomp.h").read_text(encoding="utf-8")
                old = ppu_halfword.transform(source)
                changed = ppu_halfword.transform(source, header)
                marker = "vm_raw_ld16(&value,"
                self.assertEqual(changed.count(marker), 2)
                for op in ("vm_raw_ld16(", "vm_raw_st16("):
                    self.assertEqual(changed.count(op), old.count(op))
                edited = header.replace("VM_RAW_ST(uint64_t, ea,", "other_store(uint64_t, ea,")
                self.assertEqual(ppu_halfword.transform(source, edited), old)
                # A changed back edge or an additional entrance invalidates
                # just that loop. The SIMD-only translation still applies.
                labels = re.findall(r"^(loc_\w+):\n    \{\n        const ppu_vr lo=", changed, re.M)
                self.assertEqual(len(labels), 2)
                for label in labels:
                    jump = f"goto {label};"
                    for code in (source.replace(jump, "break;"), source + "\n" + jump):
                        self.assertEqual(ppu_halfword.transform(code, header).count(marker), 1)

    @unittest.skipUnless(CXX.is_file(), "Requires the kit compiler")
    def test_address_order_and_last_registers(self):
        loops = []
        for reg, sub in ((7, True), (10, False)):
            compare = f"        ctx->cr = uint32_t(ctx->gpr[{reg}]) == uint32_t(ctx->gpr[0]) ? 2 : 8;"
            loop = ppu_halfword.local_loop("start", reg, sub, compare)
            loops.append(f"static void loop{reg}(Context* ctx) {{\n{loop}\n}}")
        # The helpers model a 256-byte circular window. Every read and write
        # must occur in the same order, even over a 32-bit address wrap.
        code = r"""
#include "ppu_halfword.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
struct ppu_vr { uint16_t h[8]; };
struct Context { uint64_t gpr[32]; ppu_vr vr[32]; uint32_t cr; };
static ppu_vr memory[16];
static uint32_t expected;
static bool pending;
static void vm_raw_ld16(void *p, uint64_t a) {
    assert(!pending && a == expected);
    pending = true;
    memcpy(p, &memory[(a >> 4) & 15], 16);
}
static void vm_raw_st16(uint64_t a, const void *p) {
    assert(pending && a == expected);
    pending = false;
    expected += 16;
    memcpy(&memory[(a >> 4) & 15], p, 16);
}
""" + "\n".join(loops) + r"""
int main() {
    for (int reg : {7, 10}) for (uint64_t start : {33ull, 0xfffffff7ull, ~0ull})
    for (uint32_t limit : {0u, 7u, 49u, 80u, 129u}) {
        Context a{};
        for (int i=0; i<16; ++i) for (int j=0; j<8; ++j) {
            memory[i].h[j] = (i * 1003 + j * 6791);
            a.vr[i].h[j] = (i * 3711 + j * 203);
        }
        a.gpr[reg]=start; a.gpr[0]=limit;
        Context b=a;
        ppu_vr ref[16]; memcpy(ref, memory, sizeof ref);
        expected=uint32_t(start) & ~15u;
        (reg == 7 ? loop7 : loop10)(&a);
        do {
            b.gpr[9]=uint32_t(b.gpr[reg]);
            b.gpr[reg]+=16;
            auto& v=ref[(b.gpr[9] >> 4) & 15];
            for (int j=0; j<8; ++j) {
                auto be=[](uint16_t x){return __builtin_bswap16(x);};
                int x=be(v.h[j]);
                int low=x>be(b.vr[11].h[j]), high=x>be(b.vr[12].h[j]);
                int delta=(-low-high) & be(b.vr[10].h[j]);
                b.vr[0].h[j]=be(delta);
                b.vr[13].h[j]=uint16_t(-high);
                v.h[j]=be(x+(reg==7 ? -delta : delta));
            }
            b.vr[1]=v;
        } while (uint32_t(b.gpr[reg]) < limit);
        b.cr = uint32_t(b.gpr[reg]) == limit ? 2 : 8;
        assert(!pending && expected == (uint32_t(b.gpr[reg]) & ~15u));
        assert(!memcmp(memory,ref,sizeof ref) && a.cr==b.cr);
        assert(!memcmp(a.gpr,b.gpr,sizeof a.gpr) && !memcmp(a.vr,b.vr,sizeof a.vr));
    }
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"fixture.cpp", Path(tmp)/"fixture.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([CXX, "-std=c++20", "-O2", "-msse4.1", "-I", ROOT/"src",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
