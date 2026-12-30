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
                self.assertEqual(layout.apply("pose_view.h",raw),moved if title in (r.JP,r.ASIA) else raw)
                self.assertEqual(layout.apply("input.inc",raw),raw)

    def test_only_exact_tokens(self):
        raw=b"0x068390000ull 0x06a5900010000000 0x06839001 0x02608401 0x06839000_tag a0x06839000"
        self.assertEqual(r.Layout(r.JP).apply("pose_view.h",raw),raw)

    def test_stage_six_motion_inputs(self):
        # Material IDs are distinct from the relocated render surfaces.
        sample=b"0x027be700 0x01ce7800 0x08d39000 0x06a59000 0x07339000"
        east=b"0x027be700 0x01ce7800 0x06d39000 0x04a59000 0x05339000"
        for title in (r.US,r.EU,r.JP,r.ASIA):
            with self.subTest(title=title):
                self.assertEqual(r.Layout(title).apply("pose_skin.inc",sample),
                                 east if title in (r.JP,r.ASIA) else sample)

    def test_eastern_grid_workers(self):
        root=Path(r.__file__).resolve().parent.parent
        template=(root/"src/grid_codegen.py").read_bytes()
        for title in (r.JP,r.ASIA):
            layout=r.Layout(title)
            with self.subTest(title=title):
                grid=layout.profile["grid"]
                jobs={int(addr,16)+0x10000 for addr in layout.jobs.values()}
                self.assertEqual(len(set(grid.values())),12)
                for old,new in grid.items():
                    self.assertIn(int(new,16),jobs)
                    self.assertEqual(layout.apply("grid_codegen.py",("0x"+old).encode()),
                                     ("0x"+new).encode())
                generated=layout.apply("grid_codegen.py",template)
                for addr in ("662200","679a80","65b780","663080","684e80","67ec00"):
                    self.assertIn(("0x"+grid[addr]).encode(),generated)
                self.assertEqual(re.findall(rb'[0-9a-f]{64}',generated),
                                 re.findall(rb'[0-9a-f]{64}',template))
                other=b"0x66220000 0x662200u 0x00000838 0x65ea80"
                self.assertEqual(layout.apply("grid_codegen.py",other),other)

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
