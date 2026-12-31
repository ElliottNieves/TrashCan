"""Check the descriptor eviction policy with synthetic artwork and texture slots."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe" if os.name == "nt" else shutil.which("cc")


@unittest.skipUnless(CC and Path(CC).is_file(), "Requires a C compiler")
class ArtResidency(unittest.TestCase):
    def test_cold_splashes_and_manual_history(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp)/"residency.c"
            src.write_text(FIXTURE, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=5)


FIXTURE = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
enum { MAX_TEXTURES=32, MAX_RETIRED_TEXTURES=8 };
typedef struct {char id[65]; u32 w,h;} tp_art_item;
typedef struct {
    u32 tp_art_kind,tp_art_rgba,tex,tp_prompt,tp_region,last_hash_frame;
    uint64_t last_use_serial;
} texcache_t;
static struct {u32 count; tp_art_item pages[20];} tp_manual;
static struct {u32 splash_count; char splash[1][65];} tp_art;
#include "art_residency.inc"

int main(void){
    tp_art_item item={"splash",4096,4096};
    assert(!tp_art_residency_kind(&item,1));
    tp_art.splash_count=1;
    strcpy(tp_art.splash[0],item.id);
    assert(tp_art_residency_kind(&item,1)==TP_ART_SPLASH);
    assert(!tp_art_residency_kind(&item,2));
    item.h=2048;
    assert(!tp_art_residency_kind(&item,1));
    item.h=4096;
    item.id[5]='X';
    assert(!tp_art_residency_kind(&item,1));
    tp_manual.pages[0]=item;
    tp_manual.count=1;
    assert(tp_art_residency_kind(&item,1)==TP_ART_MANUAL);

    texcache_t slots[MAX_TEXTURES]={0};
    slots[0]=(texcache_t){TP_ART_SPLASH,1,1,0,0,50,100};
    for(u32 i=1;i<6;i++)slots[i]=slots[0];
    slots[1].tp_prompt=1;
    slots[2].tp_region=2;
    slots[3].tex=0;
    slots[4].tp_art_rgba=0;
    slots[5].tp_art_kind=0; /* Rebound at the same address as an ordinary image. */
    assert(tp_art_cold_slot(slots,6,79,1,0)==MAX_TEXTURES);
    assert(tp_art_cold_slot(slots,6,80,0,0)==MAX_TEXTURES);
    assert(tp_art_cold_slot(slots,6,80,1,7)==MAX_TEXTURES);
    assert(tp_art_cold_slot(slots,6,80,1,6)==0);
    slots[0].last_hash_frame=UINT32_MAX-2;
    assert(tp_art_cold_slot(slots,6,0,1,0)==MAX_TEXTURES);
    slots[0].tp_art_kind=0;
    assert(tp_art_cold_slot(slots,6,100,1,0)==MAX_TEXTURES);

    /* Four pages maximum on the normal forward route. A turn may need
       the current page plus three others. Preserve the last three binds. */
    memset(slots,0,sizeof(slots));
    u32 count=0;
    for(u32 i=1;i<=20;i++){
        u32 slot=tp_art_cold_slot(slots,count,i,1,0);
        if(slot==MAX_TEXTURES)slot=count++;
        else assert(slots[slot].tex==i-4);
        slots[slot]=(texcache_t){TP_ART_MANUAL,1,i,0,0,i,i};
        assert(count<=4);
    }
    assert(count==4);
    slots[0].last_use_serial=21; /* Back to page 17. */
    slots[0].last_hash_frame=21;
    assert(tp_art_cold_slot(slots,count,21,1,0)==1);
    slots[1].last_hash_frame=21;
    assert(tp_art_cold_slot(slots,count,22,1,0)==MAX_TEXTURES);
    slots[4]=(texcache_t){TP_ART_SPLASH,1,55,0,0,1,12};
    assert(tp_art_cold_slot(slots,5,70,1,0)==4);
    return 0;
}
"""
