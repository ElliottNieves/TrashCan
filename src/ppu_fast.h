#pragma once
// Include the upstream reference before redirecting just four translated ops.
#include "ppu_vmx.h"
extern "C" {
void tp_add(void*,const void*,const void*,uint32_t);
void tp_sub(void*,const void*,const void*,uint32_t);
void tp_madd(void*,const void*,const void*,const void*,uint32_t);
void tp_nmsub(void*,const void*,const void*,const void*,uint32_t);
}
#define vmx_vaddfp tp_add
#define vmx_vsubfp tp_sub
#define vmx_vmaddfp tp_madd
#define vmx_vnmsubfp tp_nmsub
