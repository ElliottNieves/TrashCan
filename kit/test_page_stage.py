"""Validate the real D3D12 page recording path using a fake command list."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires the Windows kit toolchain")
class PageStage(unittest.TestCase):
    def test_transfer_ownership_and_early_turn(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)/"transfer.c"
            source.write_text(FIXTURE, encoding="ascii")
            exe = source.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Werror", "-I", ROOT/"src",
                            source, "-ldxguid", "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=10)


FIXTURE = r"""
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef struct {char id[65];u8 *base;int seen;} tp_art_item;
static struct {tp_art_item *manual_first[2],*boot_first[2],*outlamp,*gameover;int page_stage,timing;} tp_art;
static struct {tp_art_item *pending,*desired;volatile LONG status;u8 *pixels;} tp_manual;
static void tp_manual_pump(void){}
static tp_art_item *large_card;
static tp_art_item *tp_menu_large_card(void){return large_card;}
static struct {
    ID3D12Device *dev;
    ID3D12Resource *upload;
    ID3D12GraphicsCommandList *list;
    u8 *upload_mapped;
    u32 upload_used,n_retired_textures;
} g;
enum {UPLOAD_SIZE=256u<<20, MAX_RETIRED_TEXTURES=8};
static u32 g_ld_frames=300,copies,ready,retired,allocated,budget;
static ID3D12Resource texture;
static int tp_menu_upload_budget(void){return budget;}
static unsigned spare=2048,queries;
int tp_menu_spare(unsigned mb){++queries;return spare>=mb;}
static void ld_profile_note_ring_highwater(void){}
static void retire_texture(ID3D12Resource *t){assert(t==&texture);++retired;}
static HRESULT STDMETHODCALLTYPE create(ID3D12Device *dev,const D3D12_HEAP_PROPERTIES *heap,
        D3D12_HEAP_FLAGS flags,const D3D12_RESOURCE_DESC *desc,D3D12_RESOURCE_STATES state,
        const D3D12_CLEAR_VALUE *cv,REFIID iid,void **out){
    assert(desc->Width==4096 && desc->Height==4096 && state==D3D12_RESOURCE_STATE_COPY_DEST);
    assert(heap->Type==D3D12_HEAP_TYPE_DEFAULT && !flags && !cv);
    *out=&texture;++allocated;return S_OK;
}
static void STDMETHODCALLTYPE copy(ID3D12GraphicsCommandList *list,
        const D3D12_TEXTURE_COPY_LOCATION *dst,UINT x,UINT y,UINT z,
        const D3D12_TEXTURE_COPY_LOCATION *src,const D3D12_BOX *box){
    const D3D12_PLACED_SUBRESOURCE_FOOTPRINT *f=&src->PlacedFootprint;
    assert(!box && !x && !z && dst->pResource==&texture && y==copies*256);
    assert(f->Offset==((g.upload_used+511u)&~511u) && f->Footprint.Width==4096 && f->Footprint.Height==256);
    assert(f->Footprint.RowPitch==16384 && g.upload_mapped[f->Offset]==copies+1);
    ++copies;
}
static void STDMETHODCALLTYPE barrier(ID3D12GraphicsCommandList *list,UINT n,
        const D3D12_RESOURCE_BARRIER *b){
    assert(n==1 && copies==16 && b->Transition.pResource==&texture);
    assert(b->Transition.StateAfter==D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    ++ready;
}
#include "page_stage.inc"
static void advance(void){g.upload_used=4;++g_ld_frames;tp_page_stage();}
int main(void){
    ID3D12DeviceVtbl dv={.CreateCommittedResource=create};
    ID3D12GraphicsCommandListVtbl lv={.CopyTextureRegion=copy,.ResourceBarrier=barrier};
    ID3D12Device dev={&dv};
    ID3D12GraphicsCommandList list={&lv};
    g.dev=&dev;g.list=&list;g.upload_mapped=malloc((12u<<20)+512);
    tp_art_item first={"a",calloc(1,64u<<20),0},next={"b",NULL,0};
    assert(first.base && g.upload_mapped);
    for(int i=0;i<16;++i)first.base[i*(4u<<20)]=i+1;
    tp_art.page_stage=1;tp_art.manual_first[0]=&first;budget=1;
    g.upload_used=8u<<20;tp_page_stage();assert(!allocated);
    for(int i=0;i<15;++i){advance();assert(!tp_page_consume(first.id));}
    assert(!ready);advance();
    assert(ready==1 && copies==16 && allocated==1 && !tp_page_consume(next.id));
    assert(tp_page_consume(first.id)==&texture && !tp_page_consume(first.id));
    first.seen=1;copies=0;
    tp_manual.pending=tp_manual.desired=&next;tp_manual.pixels=first.base;
    advance();assert(!copies);
    tp_manual.status=1;advance();assert(copies==1 && !tp_page_consume(next.id));
    tp_manual.pending=NULL;g.n_retired_textures=MAX_RETIRED_TEXTURES;
    advance();assert(!retired);
    g.n_retired_textures=0;advance();assert(retired==1 && !tp_page_consume(next.id));
    tp_manual.pending=tp_manual.desired=&first;budget=0;advance();assert(allocated==2);
    budget=1;copies=0;
    for(int i=0;i<59;++i)advance();
    assert(allocated==2);
    advance();assert(allocated==3 && copies==1);
    tp_manual.pending=NULL;advance();assert(retired==2);
    g_ld_frames=1;copies=0;first.seen=0;
    tp_art.boot_first[0]=&first;
    for(int i=0;i<7;i++)advance();
    assert(copies==14 && ready==1 && !tp_page_finish(next.id,first.base));
    g.upload_used=UPLOAD_SIZE-(64u<<20);
    assert(!tp_page_finish(first.id,first.base) && copies==14);
    g.upload_used=4;
    assert(tp_page_finish(first.id,first.base)==&texture && copies==16 && ready==2);
    assert(!tp_page_finish(first.id,first.base));
    g_ld_frames=71;advance();assert(allocated==4);
    // Switching to gameplay retires the unused manual transfer and frees
    // its slot for the results card, even after the menu prefetch cutoff.
    g_ld_frames=750;copies=0;
    advance();assert(copies==1 && allocated==5);
    for(int i=1;i<16;i++)advance();
    g_ld_frames=2400;advance();assert(ready==3 && retired==2);
    unsigned polls=queries;
    for(int i=0;i<89;i++)advance();
    assert(polls==queries && retired==2);
    spare=900;advance();assert(retired==3 && !tp_pages[0].tex);
    spare=1120;g_ld_frames+=100;advance();assert(allocated==5);
    spare=1800;g_ld_frames+=100;copies=0;advance();
    assert(allocated==6 && copies==1);
    next.base=first.base;tp_art.gameover=&next;tp_art.outlamp=&first;
    first.seen=1;copies=0;advance();
    assert(retired==4 && allocated==7 && copies==1);
    for(int i=1;i<16;i++)advance();
    assert(tp_page_finish(next.id,next.base)==&texture && ready==4);
    // A main-menu image can borrow slot two. A pending manual read must
    // reclaim the slot even if the image is only partly uploaded.
    tp_art_item menu={"menu",first.base,0};
    tp_art.outlamp=NULL;large_card=&menu;
    g_ld_frames=80;copies=0;spare=1200;
    advance();assert(!copies && allocated==7);
    spare=1800;g_ld_frames+=60;advance();
    assert(copies==1 && allocated==8 && tp_pages[2].tex);
    assert(!tp_page_consume(menu.id));
    tp_manual.status=0;
    tp_manual.pending=tp_manual.desired=&next;
    advance();assert(!tp_pages[2].tex && retired==5);
    copies=0;tp_manual.status=1;
    for(int i=0;i<16;i++)advance();
    assert(!tp_page_consume(menu.id) && tp_page_consume(next.id)==&texture);
    tp_manual.pending=NULL;copies=0;
    for(int i=0;i<16;i++)advance();
    assert(ready==6 && tp_page_consume(menu.id)==&texture);
    tp_page_close();free(g.upload_mapped);free(first.base);
}
"""
