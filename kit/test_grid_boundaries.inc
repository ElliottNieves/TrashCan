// The comparison bodies are generated locally from the selected variant.
// Compare all 128 registers at the first mixed boundary and at row exit.
#include "grid_cell.h"
#include "grid_div.h"
#include "grid_interior.h"
volatile int g_spu_direct=1;
uint8_t g_spu_stack_reset_hint[1024];
static void test_interior_write(spu_context *ctx,unsigned address,u128 v){
    tp_grid_mark(address);
    test_store(ctx,address,v);
}
#include "test_interior.inc"
#include "test_div.inc"
static void check_grid_boundaries(spu_context *ref,spu_context *fast){
    static const uint8_t borrow[]={4,5,6,7,192,192,192,192,12,13,14,15,192,192,192,192};
    const unsigned start=0xc000;
    const unsigned saved=_mm_getcsr();
    tp_interior_mode=tp_grid_div_mode=2;
    tp_grid_cell_mode=tp_private_job=1;
    for(unsigned trial=0;trial<96;trial++){
        spu_context_init(ref,0);
        ref->steps=1;
        for(unsigned i=0;i<128;i++)
            for(unsigned j=0;j<4;j++)ref->gpr[i]._u32[j]=word();
        for(unsigned p=0;p<SPU_LS_SIZE;p+=4){
            uint32_t x=(word()&0x807fffffu)|((109+word()%24)<<23);
            if((p&15)==8){
                int wall=trial%4==1 || (trial%4==2 && p>=start+2048 && p<start+4096) ||
                         (trial%4==3 && p>=start+0x1140 && p<start+0x2140);
                x=wall ? 0 : 0x3f800000;
            }
            spu_ls_write32(ref,p,x);
        }
        ref->gpr[1]._u32[0]=0xb200;
        ref->gpr[15]._u32[0]=start;
        ref->gpr[82]._u32[0]=(trial&4)?start+16:0x18000;
        ref->gpr[83]._u32[0]=255;
        if(trial>=80){
            unsigned dst=0x18fe0;
            ref->gpr[82]._u32[0]=dst;
            for(unsigned p=start-0x2280;p<start+0x2280+255*16;p+=16)
                spu_ls_write32(ref,p+8,0x3f800000);
            assert(tp_open_row(ref->ls,start,dst,255));
            assert(!tp_open_row(ref->ls,start,start+16,255));
            assert(!tp_open_row(ref->ls,start,TP_GRID_TAIL-32,255));
            assert(!tp_open_row(ref->ls,start,dst,254));
            if(trial<90){
                int row=(int)((trial-80)%5)-2;
                unsigned p=start+row*0x1140+8;
                if(trial<85)p-=row?0:32;
                else p+=254*16+(row?0:32);
                spu_ls_write32(ref,p,0x3f800001);
                assert(!tp_open_row(ref->ls,start,dst,255));
            }else if(trial<93){
                static const unsigned rejected[]={0,127,254};
                spu_ls_write32(ref,start+rejected[trial-90]*16,0x49800001);
            }
        }else if(trial>=64){
            const unsigned bytes=255*16;
            const unsigned dst=trial==65?TP_GRID_WIDE-32:0x18fe0;
            ref->gpr[82]._u32[0]=dst;
            memset(ref->ls+start-0x2280,0,0x4500+bytes);
            assert(tp_empty_wall_row(ref->ls,start,dst,255));
            assert(!tp_empty_wall_row(ref->ls,start,start+16,255));
            assert(!tp_empty_wall_row(ref->ls,start,TP_GRID_TAIL-32,255));
            assert(!tp_empty_wall_row(ref->ls,0x2270,dst,255));
            assert(!tp_empty_wall_row(ref->ls,SPU_LS_SIZE-0x2280,dst,255));
            assert(!tp_empty_wall_row(ref->ls,start,dst,254));
            if(trial>=66){
                const int row=(int)((trial-66)%5)-2;
                unsigned p=start+row*0x1140;
                if(trial<71)p-=row?0:32;
                else if(trial<76)p+=bytes-1+(row?0:32);
                else p+=126*16+8;
                ref->ls[p]=0x3f;
                assert(!tp_empty_wall_row(ref->ls,start,dst,255));
            }
        }
        ref->gpr[85]=ref->gpr[86]=spu_zero();
        for(unsigned i=0;i<2;i++){
            ref->gpr[85]._u32[i]=0xc1100000;
            ref->gpr[86]._u32[i]=0x41100000;
        }
        if(trial&8)ref->gpr[85]._u32[3]=1;
        *fast=*ref;fast->ls=fast->ls_store;
        tp_grid_state=TP_TRACKED;
        const int exit=inside_ref(ref);
        int state=tp_grid_state;
        tp_grid_state=TP_TRACKED;
        _mm_setcsr(saved);
        assert(inside_fast(fast)==exit);
        assert(tp_grid_state==state);
        assert(!memcmp(ref->gpr,fast->gpr,sizeof ref->gpr));
        assert(!memcmp(ref->ls,fast->ls,SPU_LS_SIZE));
        memcpy(ref->ls+0x22a0,borrow,sizeof borrow);
        uint64_t d=1+(uint64_t)word(),n=word()%(2*d);
        spu__dw_put(&ref->gpr[8],0,d);
        spu__dw_put(&ref->gpr[9],0,n);
        ref->gpr[5]._u32[0]=d>n?UINT32_MAX:0;
        if(trial&1)ref->ls[0x22a0]^=1;
        *fast=*ref;fast->ls=fast->ls_store;
        div_ref(ref);
        div_fast(fast);
        assert(!memcmp(ref->gpr,fast->gpr,sizeof ref->gpr));
        assert(!memcmp(ref->ls,fast->ls,SPU_LS_SIZE));
        _mm_setcsr(saved);
    }
    assert(tp_inside_count && tp_wall_count && tp_grid_div_hits);
}
