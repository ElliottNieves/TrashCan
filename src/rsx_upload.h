#pragma once
#include "rsx_commands.h"
#include "rsx_dispatch.h"
#include <string.h>

/* Only incrementing NV4097 uploads. Neither window contains a draw, a
 * callback, a semaphore or an immediate vertex. Never coalesce packets.
 * The register file and the legacy state use different cursor rules. */
_Static_assert(NV4097_SET_TRANSFORM_PROGRAM==0xb80 &&
               NV4097_SET_TRANSFORM_PROGRAM_LOAD==0x1e9c &&
               NV4097_SET_TRANSFORM_CONSTANT_LOAD==0x1efc &&
               NV4097_SET_TRANSFORM_CONSTANT==0x1f00 &&
               NV4097_SET_TRANSFORM_CONSTANT_DWORDS==32,
               "Review RSX upload windows");
_Static_assert(RSX_DSP_NUM_CONSTANTS==RSX_MAX_VERTEX_CONSTANTS &&
               sizeof(((rsx_state*)0)->vertex_constants[0])==16,
               "Review RSX constant layout");

static inline int tp_upload_window(u32 method,u32 n){
    if(n<2 || n>33 || (method&3))return 0;
    return (method>=0xb80 && method<=0xc00-4*n) ||
           (method>=0x1efc && method<=0x1f80-4*n);
}

/* The header was acquired by the FIFO walker. Restrict direct RAM reads
 * to one translated page of this title's main memory. Keep the control
 * registers, HLE area, MMIO and partial packets on the original path. */
static inline int tp_upload_page(u32 io,u32 n,u32 put){
    const u32 bytes=(1+n)*4;
    return !(io&3) && (io&0xfffffu)<=0x100000u-bytes &&
           (io>put || put-io>=bytes);
}
static inline int tp_upload_ram(u32 addr,u32 hle,u32 limit){
    return addr>=0x10000000u && addr<0x30000000u &&
           (addr>>20)!=(hle>>20) && (!limit || (addr>>20)<(limit>>20));
}

/* Caller already checked the method interval. Reject unusual cursors
 * BEFORE changing anything. Even identical writes increment seen[]. */
static inline int tp_upload_packet(rsx_dispatch *r,rsx_state *s,u32 method,
                                    const u8 *src,u32 n){
    const u32 id=method>>2;
    const int code=method<0x1efc;
    const u32 skip=method==0x1efc;
    const u32 length=n-skip;
    const u32 bytes=length*4;
    u32 pos,old=0,first=0,last=0;
    u32 words[33];
    for(u32 i=0;i<n;i++){
        u32 w;
        memcpy(&w,src+i*4,4);
        words[i]=__builtin_bswap32(w);
    }
    if(code){
        const u32 load=r->regs[0x1e9c/4];
        if(load>=RSX_DSP_VP_INSTR)return 0;
        pos=load*4+(id&3u);
        if(pos+length>RSX_DSP_VP_WORDS ||
           (s && s->vp_ucode_write>sizeof(s->vp_ucode)-bytes))return 0;
    }else{
        const u32 offset=id+skip-0x1f00/4;
        const u32 load=skip?words[0]:r->regs[0x1efc/4];
        if(load>=RSX_DSP_NUM_CONSTANTS)return 0;
        pos=load*4+offset;
        if(pos+length>RSX_DSP_NUM_CONSTANTS*4)return 0;
        if(s){
            const u32 base=skip?words[0]:s->transform_constant_load;
            if(base>=RSX_MAX_VERTEX_CONSTANTS)return 0;
            old=base*4+offset;
            if(old+length>RSX_MAX_VERTEX_CONSTANTS*4)return 0;
            first=old/4;
            last=(old+length-1)/4;
        }
    }
    memcpy(r->regs+id,words,n*4);
    for(u32 i=0;i<n;i++)r->seen[id+i]++;
    if(code){
        memcpy(r->vp+pos,words,bytes);
        r->regs[0x1e9c/4]=(pos+length)/4;
        if(s){
            u8 *dst=s->vp_ucode+s->vp_ucode_write;
            if(!s->vp_dirty && memcmp(dst,words,bytes))s->vp_dirty=1;
            memcpy(dst,words,bytes);
            s->vp_ucode_write+=bytes;
            if(s->vp_ucode_write>s->vp_ucode_bytes){
                s->vp_ucode_bytes=s->vp_ucode_write;
                s->vp_dirty=1;
            }
        }
    }else{
        memcpy((u8*)r->constants+pos*4,words+skip,bytes);
        if(s){
            if(skip)s->transform_constant_load=words[0];
            memcpy((u8*)s->vertex_constants+old*4,words+skip,bytes);
            if(!s->vertex_constants_dirty || first<s->vertex_constants_lo)s->vertex_constants_lo=first;
            if(!s->vertex_constants_dirty || last>s->vertex_constants_hi)s->vertex_constants_hi=last;
            s->vertex_constants_dirty=1;
        }
    }
    return 1;
}
