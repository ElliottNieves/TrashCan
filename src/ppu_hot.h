#pragma once
// Pull the exact same op implementation into only the two profiled PPU
// functions. Disable redirection while defining the reference fallback.
#undef vmx_vaddfp
#undef vmx_vsubfp
#undef vmx_vmaddfp
#undef vmx_vnmsubfp
#define TP_VECTOR_INLINE __attribute__((always_inline)) inline
#include "ppu_kernel.h"
#define vmx_vaddfp tp_add
#define vmx_vsubfp tp_sub
#define vmx_vmaddfp tp_madd
#define vmx_vnmsubfp tp_nmsub
#define tp_hot_add(d,a,b,v) tp_vector::run<tp_vector::Add>(d,a,b,nullptr,v)
#define tp_hot_sub(d,a,b,v) tp_vector::run<tp_vector::Sub>(d,a,b,nullptr,v)
#define tp_hot_madd(d,a,b,c,v) tp_vector::run<tp_vector::Madd>(d,a,b,c,v)
#define tp_hot_nmsub(d,a,b,c,v) tp_vector::run<tp_vector::Nmsub>(d,a,b,c,v)
