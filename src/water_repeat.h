#pragma once

// The generator verifies that these four registers are the only inputs,
// and that none of them is in the nine-register output span. One entry
// per site and thread. Never retain a guest pointer or a memory read.
typedef struct {
    u128 a, b, pair[2], out[9];
    unsigned csr;
    int valid;
} tp_water_memo;

static inline int tp_water_hit(const tp_water_memo *m,const u128 *g,const u128 *dst) {
    if(__builtin_expect(tp_water_mode<0,0))tp_water_init();
    if(!tp_water_mode || !m->valid || m->csr!=_mm_getcsr())return 0;
    return !memcmp(g+9,&m->a,sizeof m->a) && !memcmp(g+11,&m->b,sizeof m->b)
        && !memcmp(dst+9,m->pair,sizeof m->pair);
}

static inline void tp_water_remember(tp_water_memo *m,const u128 *g,const u128 *dst,int hit) {
    if(!tp_water_mode)return;
    if(hit){
        // In comparison mode the original ran in place. Keep its outputs.
        if(memcmp(dst,m->out,sizeof m->out)){
            fprintf(stderr,"[water-rz] liquid repeat mismatch, disabling on this thread\n");
            tp_water_mode=0;
        }
        return;
    }
    // Save the post-operation flags. A hit then preserves the same sticky
    // bits as repeating the operation. Never elide unmasked exceptions.
    m->csr=_mm_getcsr();
    m->valid=(m->csr&0x1f80u)==0x1f80u;
    m->a=g[9];m->b=g[11];
    memcpy(m->pair,dst+9,sizeof m->pair);
    memcpy(m->out,dst,sizeof m->out);
}
