"""Exercise the Windows manual reader on synthetic images with the kit decoder."""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"
LIB = ROOT/"build-probe/libdeflate.dll"


@unittest.skipUnless(os.name == "nt" and CC.is_file() and LIB.is_file(), "Requires Windows kit tools")
class ManualStream(unittest.TestCase):
    def test_forward_read_fallback_and_shutdown(self):
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            c = work/"pages.c"
            c.write_text(FIXTURE,encoding="ascii")
            exe = work/"pages.exe"
            subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2","-I",ROOT/"src",c,"-o",exe],check=True)
            shutil.copyfile(LIB,work/LIB.name)
            compressor=zlib.compressobj(1)
            block=b"\x5a"*(1<<20)
            data=b"".join(compressor.compress(block) for _ in range(64))+compressor.flush()
            header=struct.pack("<8sII",b"TPRGBA2",4096,4096)
            (work/("b"*64+".tprgba")).write_bytes(header+data)
            (work/("c"*64+".tprgba")).write_bytes(header+data[:-1])
            pixels=b"\xa4"*256
            (work/"raw").write_bytes(struct.pack("<8sII",b"TPRGBA1",8,8)+pixels)
            (work/"compressed").write_bytes(struct.pack("<8sII",b"TPRGBA2",8,8)+zlib.compress(pixels))
            rows = []
            for i in range(52):
                data = struct.pack("<8sII", b"TPRGBA2", 8, 8) + zlib.compress(bytes([i])*256)
                (work/f"{i:064x}.tprgba").write_bytes(data[:-2] if i == 7 else data)
                rows.append(f"{i:064x}\thud/item{i}\t8x8\t8x8\t{len(data)}\n")
            rows.insert(11,rows[4])
            (work/"ready.tsv").write_text("".join(rows),encoding="ascii")
            subprocess.run([exe],cwd=work,check=True,timeout=15)


FIXTURE = r"""
#include <windows.h>
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint64_t u64;
#include "art_storage.h"
typedef struct {char id[65]; u8 *base, *pixels; unsigned w,h;} tp_art_item;
static struct {
    wchar_t pack[MAX_PATH]; int timing,staging,page_stage,catalog; unsigned cached,splash_count;
    char splash[64][65];tp_art_item *manual_first[2],*boot_first[2];
    tp_art_item *outlamp,*gameover;
} tp_art;
static void tp_art_path(wchar_t *out,const wchar_t *dir,const char *id) {
    assert(swprintf(out,MAX_PATH,L"%ls\\%hs.tprgba",dir,id)>0);
}
#include "manual_pages.inc"
enum { TP_ART_RECORDS=2048 };
static tp_art_item items[TP_ART_RECORDS];
static tp_art_item *tp_art_find(const char *id,unsigned bucket){
    for(unsigned i=0;i<TP_ART_RECORDS;i++){
        tp_art_item *item=&items[(bucket+i)%TP_ART_RECORDS];
        if(!item->id[0] || !strcmp(id,item->id))return item;
    }
    return NULL;
}
static void tp_menu_register(tp_art_item *item,const char *label){
    unsigned value;
    assert(sscanf(label,"hud/item%u",&value)==1);
    assert(item->w==8 && item->h==8 && item->base[255]==value);
}
static unsigned available_gib=3;
static int memory_status(MEMORYSTATUSEX *m){
    m->ullAvailPhys=(u64)available_gib<<30;return 1;
}
#define GlobalMemoryStatusEx memory_status
#include "art_prime.inc"
#include "art_start.inc"

int main(void) {
    tp_art_codec_open();
    u8 raw[256],packed[256];
    assert(tp_art_load_exact(L"raw",raw,8,8));
    assert(tp_art_load_exact(L"compressed",packed,8,8));
    assert(!memcmp(raw,packed,256));
    assert(!tp_art_load_exact(L"compressed",packed,4,16));
    assert(!tp_art_load_exact(L"missing",packed,8,8));
    wcscpy(tp_art.pack,L".");
    tp_art.staging=1;
    assert(tp_catalog_possible(8,8,0xa5,0xaae4));
    _putenv("TP_ART_CATALOG=1");
    _putenv("TP_ART_PRIME=1");
    _putenv("TP_SHADER_BANK=.");
    assert(!tp_art_parallel_start());
    available_gib=5;
    _putenv("TP_NO_START_OVERLAP=1");
    assert(!tp_art_parallel_start());
    _putenv("TP_NO_START_OVERLAP=");
    HANDLE reader=NULL;
    tp_art_read_startup(&reader);
    assert(reader);
    tp_art_join(reader);
    tp_art_join(NULL);
    assert(tp_art.catalog && tp_catalog_possible(8,8,0x86,0xaae4));
    assert(!tp_catalog_possible(8,16,0x86,0xaae4));
    assert(!tp_catalog_possible(8,8,0x87,0xaa1b));
    assert(!tp_catalog_possible(8,8,0xa5,0xaae4));
    assert(tp_catalog_possible(12,8,0x88,0xaae4));
    assert(tp_catalog_record("menu/patch\t512x4096\t4096x4096\t9000\n"));
    assert(tp_catalog_possible(512,4096,0x87,0xaae4));
    assert(!tp_catalog_record("invalid") && !tp_catalog_record("menu/card\t0x4096\t"));
    tp_art.catalog=0;
    assert(tp_catalog_possible(8,16,0x86,0xaae4));
    // All synthetic keys collide. Reject the truncated stream and register
    // the repeated row only once, in exact manifest order across batches.
    for(int i=0;i<51;i++){
        assert(items[i].base && items[i].base[0]==i+(i>=7));
        free(items[i].base);
    }
    assert(!items[51].id[0]);
    tp_art_item first={0},next={0},bad={0},other={0};
    memset(first.id,'a',64);
    memset(next.id,'b',64);
    memset(bad.id,'c',64);
    memset(other.id,'d',64);
    tp_manual_register(first.id,"manual/Manual_us_00\t");
    tp_manual_register(other.id,"manual/Manual_jp_01\t");
    tp_manual_register(bad.id,"manual/Manual_us_02\t");
    tp_manual_register(next.id,"manual/Manual_us_01\t");
    tp_manual_register(other.id,"manual/Manual_us_01extra\t");
    assert(tp_manual.count==4);
    first.w=first.h=4096;
    u8 *pixels=first.base=malloc(64u<<20);
    assert(pixels);
    assert(tp_manual_after_upload(&first,first.base));
    assert(!first.base && tp_manual.pending);
    tp_manual_take(&other);
    assert(!other.base && tp_manual.pending);
    tp_manual_take(&next);
    assert(!tp_manual.pending && next.base==pixels && next.w==4096 && next.h==4096);
    assert(next.base[0]==0x5a && next.base[(64u<<20)-1]==0x5a);
    assert(tp_manual_after_upload(&next,next.base));
    tp_manual_take(&bad);
    assert(!bad.base && !tp_manual.pending && !tp_manual.pixels);
    /* No space to prime page zero. Use the one-off allocation instead. */
    pixels=malloc(64u<<20);
    assert(pixels && tp_manual_after_upload(&first,pixels));
    tp_manual_take(&next);
    assert(next.base==pixels && !tp_manual.pending);
    /* The successor is corrupt and never visited. A later turn replaces it. */
    assert(tp_manual_after_upload(&next,next.base));
    WaitForThreadpoolWorkCallbacks(tp_manual.work,FALSE);
    /* Hold the status flag to reproduce a skip during an in-flight read. */
    InterlockedExchange(&tp_manual.status,0);
    pixels=tp_manual.pixels;
    assert(!tp_manual_after_upload(&first,raw));
    assert(tp_manual.pending!=tp_manual.desired && tp_manual.desired->number==1);
    InterlockedExchange(&tp_manual.status,-1);
    tp_manual_pump();
    assert(tp_manual.pending==tp_manual.desired && tp_manual.pixels==pixels);
    tp_manual_take(&next);
    assert(next.base && next.base[0]==0x5a);
    tp_art.cached=64u<<20;
    first.pixels=next.base;next.base=NULL;
    assert(tp_manual_after_upload(&first,first.pixels));
    assert(!first.pixels && !tp_art.cached);
    tp_manual_take(&next);
    free(next.base);next.base=NULL;
    first.base=malloc(64u<<20);
    assert(first.base);
    assert(tp_manual_after_upload(&first,first.base));
    assert(!first.base && tp_manual.pending);
    tp_manual_close();
    assert(!tp_manual.pixels && !tp_manual.pending && !tp_manual.work);
    tp_art_codec_close();
    return 0;
}
"""
