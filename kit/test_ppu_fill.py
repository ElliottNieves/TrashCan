"""Checks for the fill generator using synthetic stores and VM helpers."""
from pathlib import Path
import re
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import ppu_fill


class FillChecks(unittest.TestCase):
    def test_single_line_bit(self):
        for first in range(0, 2048, 8):
            if (first & 127) > 64:
                self.assertNotEqual(first >> 7, (first+56) >> 7)
                continue
            index, mask = first >> 10, 1 << ((first >> 7) & 7)
            for at in range(first, first+64, 8):
                line = at >> 7
                self.assertEqual((index, mask), (line >> 3, 1 << (line & 7)))

    def test_watch_and_resume_per_store(self):
        memory = """int vm_mm_st_ok()
{
    if (watched()) return 0;
    const unsigned char *bits = current_map();
    if (bits) { const uint32_t line = ea >> 7; if ((bits[line >> 3] >> (line & 7)) & 1u) return 0; }
    return 1;
}
void vm_write64_mm() { __atomic_store_n(m->vb + ea, be, __ATOMIC_RELAXED); }"""
        offsets = list(range(56, -1, -8))
        stores = [f"vm_write64(target + 0x{i:X}, value);" for i in offsets]
        fixture = "\n"*30 + "\n".join(stores)
        code = ppu_fill.expand(fixture, memory)
        with self.assertRaisesRegex(ValueError, "bitmap"):
            ppu_fill.expand(fixture, memory.replace("ea >> 7", "ea >> 8"))
        crossing, same = code.split("const uint32_t index = first >> 10;")
        self.assertIn("if ((first & 127u) > 64u)", crossing)
        self.assertIn("line = ea >> 7", crossing)
        self.assertIn("mask = 1u << ((first >> 7) & 7u)", same)
        self.assertIn("bits[index] & mask", same)
        for path in (crossing, same):
            self.assertIn("watched()", path)
            self.assertIn("current_map()", path)
            blocks = path.split("const uint32_t ea = first + ")[1:]
            self.assertEqual(len(blocks), 8)
            for j, block in enumerate(blocks):
                self.assertEqual(int(block.split(";")[0]), offsets[j])
                self.assertLess(block.index("!ok(ea)"), block.index("goto tp_fill_resume_"))
                self.assertLess(block.index(f"goto tp_fill_resume_{j+1};"), block.index("__atomic_store_n("))
                self.assertEqual(block.count("__atomic_store_n("), 1)
        self.assertEqual(re.findall(r"^vm_write64\(.*", code, re.MULTILINE), stores)
