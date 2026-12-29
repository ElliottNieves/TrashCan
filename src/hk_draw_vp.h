#pragma once
#include <stdio.h>
#include <string.h>

/* Renderer-owned instruction memory. All four answers below are pure
 * functions of the bytes through the first D3.end. The offset in the
 * register file, branch register, shader constants and texture bindings
 * are deliberately absent. Never reuse a pointer or a program hash.
 * The second lookup, at PSO selection, independently checks live bytes. */
typedef struct {
    u32 instructions, inputs, txl;
    int uses_branch_bits;
} hk_draw_plan;
static struct {
    int enabled;
    u64 hits, misses, checked;
    hk_draw_plan plan;
    u8 program[RSX_DSP_VP_INSTR*16u];
} hk_draw_vp;

static inline hk_draw_plan hk_draw_decode(const u8 *bytes,u32 limit){
    hk_draw_plan p={0,0xffffu,0,0};
    p.instructions=rsx_vp_program_size_instrs(bytes,limit);
    if(!p.instructions)return p;
    const u32 n=p.instructions*16u;
    rsx_vp_input_analysis a={0xffffu,0};
    if(rsx_vp_analyze_inputs(bytes,n,&a)==(int)p.instructions && a.exact)
        p.inputs=a.input_mask;
    p.txl=vp_txl_unit_mask(bytes,p.instructions);
    p.uses_branch_bits=rsx_vp_uses_branch_bits(bytes,n);
    return p;
}
static inline int hk_draw_same(hk_draw_plan a,hk_draw_plan b){
    return a.instructions==b.instructions && a.inputs==b.inputs &&
           a.txl==b.txl && a.uses_branch_bits==b.uses_branch_bits;
}
static inline hk_draw_plan hk_draw_program(const u8 *bytes,u32 limit,int check){
    const u32 n=hk_draw_vp.plan.instructions*16u;
    /* Shorter available ranges always miss. For a longer range, every
     * earlier end flag and the final end flag participate in the compare.
     * Bytes beyond that end are not inputs to any of these four scans. */
    if(n && n<=limit && bytes && !memcmp(bytes,hk_draw_vp.program,n)){
        ++hk_draw_vp.hits;
        if(check){
            const hk_draw_plan expected=hk_draw_decode(bytes,limit);
            if(!hk_draw_same(hk_draw_vp.plan,expected)){
                fprintf(stderr,"[tp-draw-fail] VP analysis cache instructions=%u expected=%u\n",
                        hk_draw_vp.plan.instructions,expected.instructions);
                hk_draw_vp.enabled=0;
                hk_draw_vp.plan.instructions=0;
                return expected;
            }
            ++hk_draw_vp.checked;
        }
        return hk_draw_vp.plan;
    }
    ++hk_draw_vp.misses;
    const hk_draw_plan current=hk_draw_decode(bytes,limit);
    if(current.instructions && current.instructions<=RSX_DSP_VP_INSTR){
        memcpy(hk_draw_vp.program,bytes,current.instructions*16u);
        hk_draw_vp.plan=current;
    }
    return current;
}
