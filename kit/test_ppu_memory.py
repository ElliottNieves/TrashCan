"""Opt-in by availability of local PPU translation output.

Check generator guards in every checkout. With a completed build, also
exercise the exact reviewed functions without touching the build tree.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT/".tools/mingw/bin/clang++.exe"
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import ppu_bitmap
    import ppu_fill
    import ppu_halfword
    import hk_name_call


class MemoryHooks(unittest.TestCase):
    def test_name_lookup_without_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIsNone(hk_name_call.lookup(Path(tmp)))

    def test_lookup_preserves_dispatch_and_rejects_changed_inputs(self):
        folders = list((ROOT/".local").glob("NP*/generated"))
        if not folders:
            self.skipTest("No local translation")
        for folder in folders:
            with self.subTest(base=folder.parent.name):
                index, result = hk_name_call.lookup(folder)
                path = folder/f"ppu_recomp_{index:03}.cpp"
                source = path.read_text(encoding="utf-8")
                self.assertEqual(result.count("DRAIN_TRAMPOLINE(ctx)"),
                                 source.count("DRAIN_TRAMPOLINE(ctx)"))
                self.assertIn(result.count("tp_name_hot(ctx);"), (2, 3))
                self.assertEqual(result.count("tp_name_entry tp_name_words("), 1)
                # Each hot call shares one slow continuation. It must reuse
                # the comparison's VM snapshot, even after a byte reread.
                rest, fast = result.split("static __declspec(noinline) void tp_name_rest(", 1)[1].split(
                    "static __forceinline tp_name_entry tp_name_prefix(", 1)
                self.assertNotIn("PPU_MM_SNAP", rest)
                self.assertIn("tp_name_entry tp_name_words(", rest)
                self.assertIn("return tp_name_entry::next_word;", rest)
                self.assertIn("return tp_name_words(ctx,_mm);", fast)
                for entry in ("start", "next_byte", "done"):
                    self.assertEqual(fast.count(f"return tp_name_entry::{entry};"), 1)
                self.assertEqual(fast.count("tp_name_rest(ctx,_mm,resume);"), 1)
                sites = result.count("tp_name_hot(ctx);")
                self.assertEqual(fast.count("tp_name_rest(ctx,after,resume);"), sites)
                self.assertEqual(fast.count("after=snapshot; resume=entry;"), sites)
                self.assertEqual(fast.count("scan(ctx,_mm.vb)"), sites)
                self.assertEqual(fast.count("store.vb!=guest"), sites)
                self.assertEqual(fast.count("snapshot.vb!=guest"), sites)
                self.assertEqual(fast.count("snapshot.vb=guest;"), sites)
                self.assertEqual(fast.count("!vm_mm_st_ok(&store,sp,8)"), sites)
                self.assertEqual(fast.count("(vm_write64)(ctx->gpr[1]+0x28,ctx->gpr[2]);"), sites)
                self.assertGreater(result.count("tp_name_call(ctx);"), 20)
                with patch.object(ppu_fill, "digest", return_value="unknown"):
                    self.assertIsNone(hk_name_call.lookup(folder))
                with patch.object(ppu_fill, "HEADER", "unknown"):
                    self.assertIsNone(hk_name_call.lookup(folder))

    @unittest.skipUnless(CXX.is_file(), "Requires the kit compiler")
    def test_halfword_register_results(self):
        # Exercise both operations without a local game or generated files.
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp)/"test.cpp"
            exe = Path(tmp)/"test.exe"
            source.write_text(r"""
#include "ppu_halfword.h"
#include <cstdint>
using u16 = uint16_t;
static u16 next() {
    static uint32_t state = 72;
    state = state * 1664525u + 1013904223u;
    return state >> 16;
}
template<bool sub> bool check() {
    for (int i = 0; i < 4096; ++i) {
        u16 x[8], a[8], b[8], e[8], m[8], s[8], v[8];
        for (int j = 0; j < 8; ++j) {
            v[j] = x[j] = i < 2 ? (i ? 65535 : 0) : next();
            a[j] = j == 0 ? x[j] : next();
            b[j] = j == 1 ? x[j] : next();
            e[j] = j < 3 ? 65535 : next();
        }
        tp_half::adjust<sub>(v,m,s,a,b,e);
        for (int j = 0; j < 8; ++j) {
            auto be = [](u16 w) { return u16(w << 8 | w >> 8); };
            int first = be(x[j]) > be(a[j]);
            int second = be(x[j]) > be(b[j]);
            u16 delta = (-first - second) & be(e[j]);
            u16 value = be(x[j]) + (sub ? -delta : delta);
            if (v[j] != be(value) || m[j] != be(delta) || s[j] != u16(-second)) return false;
        }
    }
    return true;
}
int main() { return !(check<true>() && check<false>()); }
""", encoding="utf-8")
            subprocess.run([CXX, "-std=c++20", "-O2", "-msse4.1", "-I", ROOT/"src",
                            source, "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_unknown_halfword_sequences_stay_intact(self):
        for count in (0, 7, 8, 9):
            source = "vmx_vcmpgtuh(a,b);\n" * count
            self.assertEqual(ppu_halfword.transform(source), source)

    def test_halfword_sequences_match_as_a_set(self):
        units = list((ROOT/".local").glob("NP*/generated/ppu_recomp_042.cpp"))
        if not units:
            self.skipTest("No local translation")
        for unit in units:
            with self.subTest(base=unit.parents[1].name):
                code = unit.read_text(encoding="utf-8")
                changed = ppu_halfword.transform(code)
                self.assertEqual(changed.count("tp_half::adjust<true>"), 2)
                self.assertEqual(changed.count("tp_half::adjust<false>"), 2)
                self.assertNotIn("vmx_vcmpgtuh(", changed)
                self.assertEqual(ppu_halfword.transform(changed), changed)
                for match in re.finditer(r"vmx_vcmpgtuh\(", code):
                    pos = match.start()
                    edited = code[:pos] + "/* changed */ " + code[pos:]
                    self.assertEqual(ppu_halfword.transform(edited), edited)

    def test_unrecognized_inputs_stay_intact(self):
        code = "void func_000789F8(ppu_context* ctx) {\n}\n"
        for hook in (ppu_bitmap, ppu_fill):
            self.assertEqual(hook.transform(code, ""), code)
            self.assertEqual(hook.transform(code, "typedef struct ppu_mm {} ppu_mm;"), code)

    def test_installed_base_guards_and_fallbacks(self):
        folders = list((ROOT/".local").glob("NP*/generated"))
        if not folders:
            self.skipTest("No local translation")
        for folder in folders:
            with self.subTest(base=folder.parent.name):
                header = (folder/"ppu_recomp.h").read_text(encoding="utf-8")
                altered = header.replace("typedef struct ppu_mm ", "typedef struct ppu_mm  ")
                for hook, units, marker in (
                    (ppu_bitmap, ["003"], "tp_bitmap_free:"),
                    (ppu_fill, ["012", "013"], "tp_fill_resume_8:"),
                ):
                    found = 0
                    for unit in units:
                        source = (folder/f"ppu_recomp_{unit}.cpp").read_text(encoding="utf-8")
                        changed = hook.transform(source, header)
                        if source == changed:
                            continue
                        found += 1
                        self.assertEqual(changed.count(marker), 1)
                        if hook is ppu_fill:
                            self.assertEqual(changed.count("tp_name_word_equal:"), 1)
                        self.assertEqual(hook.transform(changed, header), changed)
                        self.assertEqual(hook.transform(source, altered), source)
                        altered_code = re.sub(r"^void func_([A-F0-9]+)\(ppu_context\* ctx\) \{$",
                                              r"\g<0>\n    /* changed translation */",
                                              source, flags=re.MULTILINE)
                        self.assertEqual(hook.transform(altered_code, header), altered_code)
                        self.assertEqual(source.count("vm_write64("), changed.count("vm_write64("))
                    self.assertEqual(found, 1)
