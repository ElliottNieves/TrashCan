"""Check native depth allocation policy with a synthetic two-slot renderer."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe" if os.name == "nt" else shutil.which("cc")


@unittest.skipUnless(CC and Path(CC).is_file(), "Requires a C compiler")
class LazyDepth(unittest.TestCase):
    def test_attachment_extent_in_all_regional_layouts(self):
        import regions
        header=(ROOT/"src/pose_depth_extent.h").read_bytes()
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/"extent.c"
            exe=src.with_suffix(".exe")
            for title in (regions.US,regions.EU,regions.JP,regions.ASIA):
                with self.subTest(title=title):
                    (Path(temp)/"extent.h").write_bytes(
                        regions.Layout(title).apply("pose_depth_extent.h",header))
                    src.write_text(EXTENT,encoding="ascii")
                    eastern=int(title in (regions.JP,regions.ASIA))
                    subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2",
                                    f"-DEAST={eastern}",src,"-o",exe],check=True)
                    subprocess.run([exe],check=True,timeout=5)

    def test_clips_consumers_and_allocation_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp)/"depth.c"
            src.write_text(FIXTURE, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=5)


EXTENT = r"""
#include <assert.h>
typedef unsigned u32;
typedef struct {u32 w,h;} surface_t;
static struct {
    u32 width,height,n_surfaces;
    surface_t surfaces[3];
} g={960,540,3,{{16,16},{640,360},{1024,768}}};
#include "extent.h"
int main(void) {
    const u32 targets[]={0,1,2}, small=0x08f99000-EAST*0x2000000,
              fluid=0x08019000-EAST*0x2000000;
    u32 w,h;
    tp_depth_extent(0,small,16,16,targets,1,&w,&h);
    assert(w==16 && h==16);
    tp_depth_extent(0,fluid,640,360,targets,2,&w,&h);
    assert(w==640 && h==360);
    tp_depth_extent(0,fluid,640,360,targets,3,&w,&h);
    assert(w==1024 && h==768);
    tp_depth_extent(0,0,320,180,targets,1,&w,&h);
    assert(w==960 && h==540);
    tp_depth_extent(0,fluid,320,180,targets,1,&w,&h);
    assert(w==960 && h==540);
    tp_depth_extent(1,small,16,16,targets,1,&w,&h);
    assert(w==960 && h==540);
    tp_depth_extent(0,small,16,16,targets,2,&w,&h);
    assert(w==960 && h==540);
    return 0;
}
"""


FIXTURE = r"""
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
typedef uint32_t u32;
typedef uint8_t u8;
enum { MAX_SURFACES=2 };
typedef struct {
    u32 w,h,snapshot_w,snapshot_h;
    int had_write,snapshot_valid;
    void *tex,*snapshot;
} zdepth_t;
static struct {zdepth_t zdepths[MAX_SURFACES];} g;
static unsigned calls,retired,fail;
static void tp_allocate_r32(u32 i,u32 w,u32 h){
    ++calls;
    if(fail)return;
    zdepth_t *z=g.zdepths+i;
    if(z->snapshot)++retired;
    z->snapshot=&calls;
    z->snapshot_w=w;
    z->snapshot_h=h;
    if(z->snapshot_valid)z->had_write=1;
    z->snapshot_valid=0;
}
#include "lazy_depth.inc"

int main(void){
    zdepth_t *a=&g.zdepths[0], *b=&g.zdepths[1];
    *a=*b=(zdepth_t){960,768,320,180,0,0,&g,NULL};
    /* No native consumer. Clip can grow in either dimension independently. */
    zdepth_grow_snapshot(0,512,768);
    zdepth_grow_snapshot(0,640,360);
    assert(a->snapshot_w==640 && a->snapshot_h==768);
    assert(!tp_r32_ready(0) && !calls);
    a->had_write=1;
    zdepth_grow_snapshot(0,16,16);
    assert(!calls);
    /* The first native read allocates once. Cached and cleared reads do not. */
    assert(tp_r32_ready(0) && calls==1 && !retired);
    a->snapshot_valid=1;
    a->had_write=0;
    assert(tp_r32_ready(0) && calls==1);
    zdepth_grow_snapshot(0,4096,4096);
    assert(a->snapshot_w==960 && a->snapshot_h==768 && retired==1);
    assert(!a->snapshot_valid && a->had_write && tp_r32_ready(0) && calls==2);
    a->had_write=0;
    assert(!tp_r32_ready(0) && calls==2);
    /* An unavailable native view falls back without retrying every frame. */
    fail=1;
    b->had_write=1;
    assert(!tp_r32_ready(1) && calls==3 && tp_r32_failed[1]);
    assert(!tp_r32_ready(1) && calls==3 && !tp_r32_failed[0]);
    tp_r32_failed[1]=0; /* New DSV in the same slot. */
    fail=0;
    assert(tp_r32_ready(1) && calls==4 && retired==1);
    fail=1;
    zdepth_grow_snapshot(1,960,540);
    assert(tp_r32_ready(1) && calls==5 && b->snapshot_w==320 && b->snapshot_h==180);
    return 0;
}
"""
