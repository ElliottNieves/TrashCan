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
    @unittest.skipUnless(os.name=="nt","Requires Windows thread pool")
    def test_splash_disposal_and_shutdown(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp)/"disposal.c"
            src.write_text(DISPOSAL, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2","-I",ROOT/"src",
                            src,"-o",exe], check=True)
            subprocess.run([exe],check=True,timeout=5)

    def test_menu_upload_bounds_and_retirement(self):
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/"stage.c"
            src.write_text(STAGING,encoding="ascii")
            exe=src.with_suffix(".exe")
            subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2","-I",ROOT/"src",
                            src,"-o",exe],check=True)
            subprocess.run([exe],check=True,timeout=5)

    def test_cold_splashes_and_manual_history(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp)/"residency.c"
            src.write_text(FIXTURE, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=5)


DISPOSAL = r"""
#include <windows.h>
#include <assert.h>
static HANDLE gate;
static volatile LONG seen[4];
static void release_page(void *p){
    unsigned i=*(unsigned*)p;
    assert(i<4);
    assert(InterlockedIncrement(&seen[i])==1);
    if(i<2)assert(WaitForSingleObject(gate,2000)==WAIT_OBJECT_0);
}
#define free release_page
#include "art_release.h"
#undef free
int main(void){
    unsigned id[]={0,1,2,3};
    gate=CreateEventW(NULL,TRUE,FALSE,NULL);
    assert(gate);
    tp_drop_splash(NULL);
    for(unsigned i=0;i<3;i++)tp_drop_splash(id+i);
    assert(seen[2]==1);
    SetEvent(gate);
    tp_drain_splashes();
    tp_drop_splash(id+3);
    tp_drain_splashes();
    tp_drain_splashes();
    for(unsigned i=0;i<4;i++)assert(seen[i]==1);
    CloseHandle(gate);
}
"""

STAGING = r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef struct { u32 w,h; const void *data; u32 pitch,rows; } tex_level_t;
typedef struct { u32 w,h,seen; void *staged; const void *base; char id[65]; } tp_art_item;
static struct {u32 upload_used,n_retired_textures;} g;
static struct {tp_art_item *cards[27],*outlamp; u32 next_card,next_title,staged_bytes,staging,timing;} tp_art;
static u32 g_ld_frames;
enum { UPLOAD_SIZE=256u<<20, MAX_RETIRED_TEXTURES=8, DXGI_FORMAT_R8G8B8A8_UNORM=28 };
static int budget,creates,drops;
int tp_menu_upload_budget(void){return budget;}
int tp_menu_spare(unsigned mib){return budget && (mib<1536 || budget>1);}
static void *create_texture_mipped(int fmt,const tex_level_t *t,int n){
    assert(fmt==28 && n==1 && t->w*4==t->pitch && t->rows==t->h);
    ++creates;return &creates;
}
static void retire_texture(void *p){assert(p==&creates);++drops;}
#include "menu_art.inc"
int main(void){
    tp_art_item a[20]={0};
    for(int i=0;i<20;i++){a[i].w=a[i].h=2048;a[i].base=a;}
    assert(tp_menu_slot("menu/st1_en\t512")==5);
    assert(tp_menu_slot("menu/st5\n")==9);
    assert(tp_menu_slot("menu/st10_en")==-1);
    assert(tp_menu_slot("manual/manual_en_00")==-1);
    assert(tp_menu_slot("menu/MainDish_babo_us\t512")==10);
    assert(tp_menu_slot("menu/SSP_Bonus03")==17);
    assert(tp_menu_slot("hud/hold_us\t1024")==19);
    assert(tp_menu_slot("hud/number")==23);
    assert(tp_menu_slot("hud/next_item")==-1);
    assert(tp_menu_slot("hud/next_vs")==-1);
    tp_art_item title[3]={{2048,2048,0,NULL,a},{4096,1024,0,NULL,a},{1024,1024,0,NULL,a}};
    tp_menu_register(title,"title/TMsan\t");
    tp_menu_register(title+1,"title/PRESS_START_jp\t");
    tp_menu_register(title+2,"menu/Kanban_tex_01_us\t");
    tp_art.staging=budget=1;g_ld_frames=3;g.upload_used=2u<<20;
    tp_menu_stage();assert(!creates && !tp_art.next_title);
    g.upload_used=0;
    for(int i=0;i<3;i++){tp_menu_stage();g_ld_frames+=3;}
    assert(creates==3 && !tp_art.next_card && tp_art.staged_bytes==(36u<<20));
    g_ld_frames=70;g.n_retired_textures=MAX_RETIRED_TEXTURES;
    tp_menu_stage();assert(!drops && tp_art.next_title==3);
    g.n_retired_textures=0;tp_menu_stage();
    assert(drops==3 && !tp_art.next_title && !tp_art.staged_bytes);
    creates=drops=budget=0;
    tp_menu_register(a,"menu/ma_us\t");
    tp_menu_register(a+1,"menu/ma_jp\t");
    assert(tp_art.cards[2]==a);
    tp_art.staging=1;g_ld_frames=72;
    tp_menu_stage();assert(!creates && tp_art.next_card==10);
    tp_art.next_card=0;budget=1;g.upload_used=5u<<20;
    tp_menu_stage();assert(!creates);
    g.upload_used=0;
    for(int i=0;i<10;i++)tp_art.cards[i]=a+i;
    a[0].seen=1;
    for(int i=0;i<20;i++){tp_menu_stage();g_ld_frames+=4;}
    assert(!a[0].staged && creates==5 && tp_art.staged_bytes==80u<<20);
    tp_menu_register(a+10,"hud/hold_us\t");
    g_ld_frames=264;
    tp_menu_stage();assert(!a[10].staged);
    for(int i=1;i<=5;i++)a[i].staged=NULL;
    tp_art.staged_bytes=0;
    for(int i=0;i<8;i++)tp_art.cards[10+i]=a+11+i;
    for(int i=0;i<10;i++){tp_menu_stage();g_ld_frames+=4;}
    assert(!a[10].staged && creates==13 && tp_art.staged_bytes==128u<<20);
    for(int i=11;i<18;i++)a[i].staged=NULL;
    tp_art.staged_bytes=16u<<20;
    tp_menu_stage();assert(a[10].staged && creates==14 && tp_art.staged_bytes==32u<<20);
    g_ld_frames=2400;tp_menu_stage();assert(!drops && tp_art.staging && a[10].staged);
    tp_art.outlamp=a+19;tp_art.outlamp->seen=1;g.n_retired_textures=MAX_RETIRED_TEXTURES;
    tp_menu_stage();assert(!drops);
    g.n_retired_textures=0;
    tp_menu_stage();tp_menu_stage();assert(drops==2 && !tp_art.staging && !tp_art.staged_bytes);

    memset(&tp_art,0,sizeof(tp_art));
    tp_art.staging=1;budget=2;g_ld_frames=72;creates=0;
    tp_art_item cards[10]={0};
    for(int i=0;i<10;i++){
        cards[i].base=a;
        cards[i].w=cards[i].h=i==2?4096:2048;
        if(i==2)tp_menu_register(cards+i,"menu/ma_jp\t");
        else tp_art.cards[i]=cards+i;
    }
    assert(tp_menu_large_card()==cards+2);
    for(int i=0;i<12;i++){tp_menu_stage();g_ld_frames+=4;}
    assert(!cards[2].staged && creates==9 && tp_art.staged_bytes==(144u<<20));
    cards[2].seen=1;
    assert(!tp_menu_large_card());
}
"""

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
