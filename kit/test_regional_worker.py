"""Installation checks for the two revisions of the serial graphics job."""
from pathlib import Path
import unittest

import regions

ROOT = Path(__file__).resolve().parents[1]


class WorkerLayout(unittest.TestCase):
    def test_image_guards_move_together(self):
        for title, addr in [(regions.US, "664d80"), (regions.EU, "673380"),
                            (regions.JP, "653c00"), (regions.ASIA, "653f00")]:
            with self.subTest(title=title):
                profile = regions.Layout(title)
                east = title in (regions.JP, regions.ASIA)
                ident = "303656094" if east else "309104537"
                key = "6DFBD85FE76CEB3F" if east else "A4084A2A2EE2BFB4"

                def rendered(file):
                    return profile.apply(file, (ROOT / "src" / file).read_bytes()).decode()

                fast = rendered("fast.cmake")
                self.assertIn(f"image_id=={ident} && ea_bin==0x{addr} && size_bin==81408", fast)
                self.assertIn(f"n==81408 && vm_base && image==vm_base+0x{addr}", fast)
                self.assertIn(f"ea_bin!=0x{addr} || image_id!={ident}", rendered("stage_job.cmake"))
                store = rendered("stage_store.inc")
                self.assertIn(f"image!=vm_base+0x{addr}", store)
                self.assertIn(f"known->id!=0x{key}ull", store)
                self.assertIn(f"prepared>=0?0x{key}ull:", rendered("stage_workload.cmake"))
                if east:
                    self.assertNotIn("0x" + addr, rendered("fifo_publish.inc"))
                    self.assertNotIn("0x" + addr, rendered("fifo_publish.cmake"))
