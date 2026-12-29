#pragma once
#include <stdint.h>
#include <string.h>

// Every draw still owns a complete, aligned 8 KiB constant block. Copy the
// union of the rows referenced by the RSX program AND the generated HLSL.
// Reject indirection or an unfamiliar declaration and copy all 512 rows.
typedef struct {
    uint16_t first, bytes;
} tp_copy_range;
typedef struct {
    unsigned count, bytes;
    tp_copy_range range[12];
} tp_constant_plan;

static inline tp_constant_plan tp_constant_ranges(const uint8_t *program, unsigned instructions,
                                                   const char *hlsl) {
    const tp_constant_plan full={1,8192,{{0,8192}}};
    if(!hlsl || !program || !instructions || instructions>512)return full;
    const char decl[]="float4 vp_c[512];";
    const char *array=strstr(hlsl,decl);
    if(!array || strstr(hlsl,"vp_c")!=array+7)return full;
    uint8_t lines[128]={0};
    for(const char *p=array+sizeof(decl)-1; (p=strstr(p,"vp_c"))!=NULL; ){
        p+=4;
        if(*p!='[')return full;
        ++p;
        if(*p<'0' || *p>'9')return full;
        unsigned index=0;
        while(*p>='0' && *p<='9'){
            index=index*10u+(unsigned)(*p++-'0');
            if(index>=512)return full;
        }
        if(*p!=']')return full;
        lines[index>>2]=1;
    }
    // The x64 port stores VP words little-endian. One instruction can
    // choose one constant row, shared across its three source operands.
    for(unsigned i=0;i<instructions;i++){
        uint32_t words[4];
        memcpy(words,program+i*16u,16);
        const unsigned d1=words[1],d2=words[2],d3=words[3];
        if(((d2>>23)&3)==3 || ((d2>>6)&3)==3 || ((d3>>21)&3)==3){
            if(d3&2)return full;
            lines[(d1>>14)&127]=1;
        }
    }
    tp_constant_plan out={0};
    for(unsigned i=0;i<128;){
        if(!lines[i]){++i;continue;}
        unsigned start=i;
        while(i<128 && lines[i])++i;
        if(out.count>=12)return full;
        tp_copy_range *r=&out.range[out.count++];
        r->first=(uint16_t)(start*64);
        r->bytes=(uint16_t)((i-start)*64);
        out.bytes+=r->bytes;
    }
    return out;
}

static inline void tp_apply_constants(const tp_constant_plan *plan, uint8_t *dst,
                                      const void *constants) {
    const uint8_t *src=(const uint8_t*)constants;
    for(unsigned i=0;i<plan->count;i++){
        const tp_copy_range *r=plan->range+i;
        memcpy(dst+r->first,src+r->first,r->bytes);
    }
}
