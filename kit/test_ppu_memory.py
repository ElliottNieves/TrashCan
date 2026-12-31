"""Opt-in by availability of local PPU translation output.

Check generator guards in every checkout. With a completed build, also
exercise the exact reviewed functions without touching the build tree.
"""
import re
import sys
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import ppu_bitmap
    import ppu_fill


class MemoryHooks(unittest.TestCase):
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
