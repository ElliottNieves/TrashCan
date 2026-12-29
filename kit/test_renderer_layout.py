"""Local renderer bindings must match the selected executable, independent of art."""
import re
import unittest
from pathlib import Path

import regions as r


class RendererLayout(unittest.TestCase):
    def test_known_locations(self):
        raw=b"0x06839000 0x06a59000 0x06C79000 0x07439000 0x08d39000 0x02608400u 0x02708400U"
        moved=b"0x04839000 0x04a59000 0x04c79000 0x05439000 0x06d39000 0x02607800u 0x02707800U"
        for title in (r.US,r.EU,r.JP,r.ASIA):
            layout=r.Layout(title)
            with self.subTest(title=title):
                self.assertEqual(layout.apply("aspect.inc",raw),moved if title in (r.JP,r.ASIA) else raw)
                self.assertEqual(layout.apply("input.inc",raw),raw)

    def test_only_exact_tokens(self):
        raw=b"0x068390000ull 0x06a5900010000000 0x06839001 0x02608401 0x06839000_tag a0x06839000"
        self.assertEqual(r.Layout(r.JP).apply("pose_view.h",raw),raw)

    def test_renderer_coverage(self):
        # The build kit includes these project templates. Check for new files
        # using an existing surface outside the renderer allowlist.
        targets=r._VIDEO_TARGETS.union(r._FLUID_FIELDS)
        pattern=re.compile(rb"\b0x([0-9a-fA-F]{7,8})(?=[uU]?\b)")
        def addresses(raw):
            return {int(addr,16) for addr in pattern.findall(raw)} & targets
        seen=set()
        for path in (Path(r.__file__).resolve().parent.parent/"src").rglob("*"):
            if not path.is_file():
                continue
            raw=path.read_bytes()
            literals=addresses(raw)
            if not literals:
                continue
            seen.update(literals)
            for title in (r.JP,r.ASIA):
                with self.subTest(name=path.name,title=title):
                    self.assertFalse(addresses(r.Layout(title).apply(path.name,raw)))
        self.assertEqual(seen,targets)
