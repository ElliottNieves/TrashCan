"""Compare the locally generated grid stencils with their original lifted loops."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"
FIXTURES = ROOT/"build-probe/tp_grid"

CHECK = r"""
#include "spu_context.h"
#include "spu_helpers.h"
#include "grid_math.h"
#include "grid_reset.h"
#include "grid_stencil.h"
#include "grid_pressure.h"
#include "grid_fields.h"
#include "grid_expand.h"
#include "grid_row.h"
#include <assert.h>

__declspec(thread) int tp_private_job, tp_edge_simd, tp_grid_state;
#define test_stencil tp_grid_stencil
#define test_pressure tp_grid_pressure
#define test_smooth tp_grid_smooth
#define test_divergence tp_grid_divergence
static unsigned expanded;
static int test_expand(uint8_t *ls,unsigned dst,unsigned count,unsigned a,unsigned b,unsigned table){
    int used=tp_grid_expand(ls,dst,count,a,b,table);
    expanded+=used;
    return used;
}
static void test_stencil_store(uint8_t *ls,unsigned addr,u128 val){
    tp_grid_mark(addr);
    tp_store(ls,addr,val);
}
static u128 test_load(spu_context *ctx,unsigned addr){
    u128 value;
    for(int i=0;i<4;i++)value._u32[i]=spu_ls_read32(ctx,(addr&0x3fff0)+4*i);
    return value;
}
static void test_store(spu_context *ctx,unsigned addr,u128 value){
    for(int i=0;i<4;i++)spu_ls_write32(ctx,(addr&0x3fff0)+4*i,value._u32[i]);
}
#include "test_stencil.inc"
#include "test_pressure.inc"
#include "test_smooth.inc"
#include "test_divergence.inc"
#include "test_expand.inc"
static unsigned prefix_count;
#include "test_row.inc"
static uint32_t word(void){
    static uint32_t state=18347;
    state^=state<<13;
    state^=state>>17;
    state^=state<<5;
    return state;
}
#include "test_grid_boundaries.inc"
int main(void){
    static spu_context ref, fast, previous;
    const unsigned src=0x5000;
    spu_context_init(&ref,0);
    g_spu_ls_rdiag=g_spu_ls_wdiag=0;
    typedef void (*run)(spu_context *);
    run control[]={control_stencil,control_pressure,control_smooth,control_divergence};
    run candidate[]={fast_stencil,fast_pressure,fast_smooth,fast_divergence};
    for(unsigned trial=0;trial<768;trial++){
        const unsigned job=(trial>>6)&3;
        for(unsigned i=0;i<128;i++)
            for(unsigned j=0;j<4;j++)ref.gpr[i]._u32[j]=word();
        for(unsigned p=src-0x1020;p<src+0x2020;p+=4){
            uint32_t w=word();
            if(trial%4==0)w=(w&0x807fffff)|((word()%146)<<23);
            if(trial%4==1)w=(w&0x807fffff)|((108+word()%29)<<23);
            if(trial%4==2)w&=0x807fffff;
            spu_ls_write32(&ref,p,w);
        }
        assert(tp_stencil_bounded(ref.ls,src)==(trial%4!=3));
        ref.gpr[18]._u32[0]=src;
        ref.gpr[19]._u32[0]=255;
        ref.gpr[20]._u32[0]=(trial&8)?0x24000:0x3f000;
        ref.gpr[21]=ref.gpr[22]=spu_zero();
        for(unsigned j=0;j<2;j++){
            ref.gpr[21]._u32[j]=0xc1100000;
            ref.gpr[22]._u32[j]=0x41100000;
        }
        for(unsigned j=0;j<3;j++)ref.gpr[23+j]=spu_cwd(spu_zero(),8-4*j);
        if(job==1){
            const unsigned vel=(trial&16)?0x24000:0x30000;
            ref.gpr[15]._u32[0]=src;
            ref.gpr[16]._u32[0]=ref.gpr[20]._u32[0];
            ref.gpr[17]._u32[0]=255;
            ref.gpr[18]._u32[0]=vel;
            for(unsigned j=0;j<5;j++)ref.gpr[19+j]=ref.gpr[21+j];
            for(unsigned p=vel;p<vel+0x1000;p+=4)
                spu_ls_write32(&ref,p,(word()&0x807fffff)|((word()%146)<<23));
            if(trial&32)spu_ls_write32(&ref,vel+0xfdc,0xff800001u);
        }else if(job==2){
            ref.gpr[9]._u32[0]=src;
            ref.gpr[10]._u32[0]=255;
            ref.gpr[11]._u32[0]=ref.gpr[20]._u32[0];
            ref.gpr[12]=spu_ilhu(0x3f80);
            if(trial&32)ref.gpr[12]._u32[3]^=1;
        }else if(job==3){
            ref.gpr[1]._u32[0]=0xb200+(trial&32?4:0);
            ref.gpr[16]._u32[0]=src;
            ref.gpr[17]._u32[0]=ref.gpr[20]._u32[0];
            ref.gpr[18]._u32[0]=255;
        }
        if(job==0 && trial>=256 && trial<320 && trial%4!=3){
            for(unsigned p=src-0x1020;p<src+0x2000;p+=16){
                spu_ls_write32(&ref,p+8,0x3f800000);
                if((p&127)==0)spu_ls_write32(&ref,p,0x80000000);
                if((p&127)==16)spu_ls_write32(&ref,p+4,0x00800000);
            }
            if(trial&32)spu_ls_write32(&ref,src+(trial&16?0x1ff8:-0x1018),0x3f800001);
#ifdef TP_SSE_GRID
            assert(tp_stencil_unit(ref.ls+src-0x1020)==!(trial&32));
#endif
        }
        if(trial>=512){
            unsigned kind=(trial>>1)&7;
            memset(ref.ls+src-0x1020,0,0x3020);
            if(job==1){
                unsigned vel=ref.gpr[18]._u32[0];
                memset(ref.ls+vel,0,0x1000);
                if(kind!=0)for(unsigned p=src-0x1020;p<src+0x2000;p+=16)
                    spu_ls_write32(&ref,p+12,0x3f800000);
                if(kind==2)spu_ls_write32(&ref,vel+253*16,0x3f800000);
            }
            assert(tp_empty_stencil(ref.ls,src,job==1));
            if(kind>=3){
                static const int offsets[]={-0x1020,0x1ffc,0x1020,125*16+8,252*16};
                spu_ls_write32(&ref,src+offsets[kind-3],0x40000000);
                assert(!tp_empty_stencil(ref.ls,src,job==1));
            }
        }
        fast=ref;fast.ls=fast.ls_store;
        tp_private_job=trial&1;
        tp_edge_simd=!tp_private_job;
        unsigned env=_mm_getcsr();
        control[job](&ref);
        _mm_setcsr(env);
        tp_grid_state=TP_TRACKED;
        candidate[job](&fast);
        assert(_mm_getcsr()==env);
        assert(!memcmp(ref.gpr,fast.gpr,sizeof ref.gpr));
        assert(!memcmp(ref.ls,fast.ls,SPU_LS_SIZE));
    }
    // Both known table offsets, selected by the generated loop.
    // Shift the second pass so each of the 65,536 possible input words
    // runs in the prefix even when it first landed in the lifted tail.
    for(unsigned trial=0;trial<160;trial++){
        unsigned dst=0x13ff0;
        for(unsigned j=0;j<1024;j+=2){
            unsigned n=(1024*trial+j+16*(trial>=64))&65535;
            spu_ls_write32(&ref,src+2*j,(n<<16)|(n+1));
        }
        for(unsigned table=0xc00;table<=0xc20;table+=16)
            for(unsigned j=0;j<4;j++)
                spu_ls_write32(&ref,table+4*j,trial>=128 ? word() :
                    0x80800001u+0x202u*(j+4*((table>>4)&1)));
        if(trial==158)dst=src;
        if(trial==159)dst=0xc00;
        ref.gpr[21]._u32[0]=dst;
        ref.gpr[22]._u32[0]=63;
        ref.gpr[23]._u32[0]=src;
        ref.gpr[24]._u32[0]=src+16;
        fast=ref;fast.ls=fast.ls_store;
        tp_private_job=1;
        tp_grid_state=TP_TRACKED;
        control_expand(&ref);
        fast_expand(&fast);
        assert(!memcmp(ref.gpr,fast.gpr,sizeof ref.gpr));
        assert(!memcmp(ref.ls,fast.ls,SPU_LS_SIZE));
    }
    assert(expanded==158);
    for(unsigned trial=0;trial<128;trial++){
        const unsigned a=0x6000,b=0x2000,dst=0x9000;
        for(unsigned j=0xf00;j<dst;j+=4){
            unsigned exponent=trial&1 ? word()%147 : 110+word()%20;
            spu_ls_write32(&ref,j,(word()&0x807fffff)|(exponent<<23));
        }
        if(trial&2)spu_ls_write32(&ref,a+16*(2*trial%252),0xff800001);
        ref.gpr[1]._u32[0]=0xb3e0;
        ref.gpr[21]._u32[0]=a;
        ref.gpr[22]._u32[0]=b;
        ref.gpr[23]._u32[0]=dst;
        ref.gpr[24]=spu_il(255);
        spu_ls_write32(&ref,TP_ROW_CONSTANT,trial&4 ? 0x40400000 : 0x40500000);
        spu_ls_write32(&ref,TP_ROW_CONSTANT+4,0);
        // The packed output of an earlier test can overlap the second
        // double in this table. Exercise the high-exponent case explicitly.
        spu_ls_write32(&ref,TP_ROW_CONSTANT+8,trial&8 ? 0x7f800000 : 0);
        spu_ls_write32(&ref,TP_ROW_CONSTANT+12,0);
        fast=ref;fast.ls=fast.ls_store;
        previous=ref;previous.ls=previous.ls_store;
        unsigned env=_mm_getcsr();
        tp_control(&ref);
        // The raw control exposes host exception flags from each scalar
        // operation. The shipping row helper scopes them, except for the
        // lifted tail. Check all guest bytes against the raw control and
        // all host flags against the previous row helper.
        _mm_setcsr(env);
#ifdef TP_SSE_GRID
        tp_row_sse_mode=0;
#else
        tp_row_wide_mode=0;
#endif
        tp_candidate(&previous);
        unsigned expected=_mm_getcsr();
        assert((expected&~63u)==(env&~63u));
        _mm_setcsr(env);
#ifdef TP_SSE_GRID
        tp_row_sse_mode=1;
#else
        tp_row_wide_mode=1;
#endif
        tp_candidate(&fast);
        assert(_mm_getcsr()==expected && !memcmp(ref.gpr,fast.gpr,sizeof ref.gpr));
        _mm_setcsr(env);
        assert(!memcmp(ref.ls,fast.ls,SPU_LS_SIZE));
    }
    assert(prefix_count==128);
    check_grid_boundaries(&ref,&fast);
}
"""


@unittest.skipUnless(CC.is_file() and all((FIXTURES/f"test_{job}.inc").is_file()
                     for job in ("stencil", "pressure", "smooth", "divergence", "expand", "row",
                                 "interior", "div")),
                     "Requires local SPU translation fixtures")
class Stencil(unittest.TestCase):
    def test_registers_storage_and_rounding(self):
        variants = [["-msse4.1", "-DTP_SSE_GRID"]]
        eastern = "test_load(ctx, 0xC30)" in (FIXTURES/"test_row.inc").read_text(encoding="utf-8")
        constants = ["-DTP_ROW_CONSTANT=0xc30"] if eastern else []
        if os.environ.get("TP_TEST_AVX2") == "1":
            variants.append(["-mavx2", "-mfma"])
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)/"check.c"
            exe = Path(temp)/"check.exe"
            source.write_text(CHECK, encoding="utf-8")
            for flags in variants:
                with self.subTest(flags=flags):
                    subprocess.run([CC, "-O2", "-fms-extensions", "-ffp-model=strict",
                                    "-ffp-contract=off", "-fno-strict-aliasing", "-fwrapv", *flags, *constants,
                                    "-DSPU_DIRECT_TAILCALLS", "-I", ROOT/"src", "-I", FIXTURES,
                                    "-I", ROOT/"kit",
                                    "-I", ROOT/"ps3recomp/runtime/spu", "-I", ROOT/"ps3recomp/include",
                                    source, "-o", exe], check=True)
                    subprocess.run([exe], check=True)
