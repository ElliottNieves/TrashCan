#include "cpu_dispatch.h"
#include <cstdlib>
#include <cstdio>
#include <intrin.h>

// Clang's MinGW headers require the intrinsic to be in an XSAVE-enabled
// function. Keep the rest of the dispatcher safe for baseline CPUs.
__attribute__((target("xsave"), noinline))
static bool ymm_enabled(){return (_xgetbv(0)&6)==6;}

static int choose_cpu(){
    int r[4]{};
    __cpuid(r,0);
    const int maxLeaf=r[0];
    if(maxLeaf>=1)__cpuid(r,1);
    constexpr unsigned base=(1u<<9)|(1u<<19);
    const unsigned c=unsigned(r[2]);
    if(maxLeaf<1 || (c&base)!=base){
        std::fprintf(stderr,"[tp-cpu] SSSE3 and SSE4.1 required\n");
        std::exit(2);
    }
    // Never execute XGETBV without OSXSAVE. Require both XMM and YMM state.
    constexpr unsigned fma=(1u<<12)|(1u<<27)|(1u<<28);
    const char* force=std::getenv("TP_FORCE_SSE41");
    if((force && force[0]=='1' && force[1]==0) || maxLeaf<7 ||
       (c&fma)!=fma || !ymm_enabled())return 0;
    __cpuidex(r,7,0);
    return (r[1]&(1<<5))!=0;
}
// The generated SPU registry runs in a C constructor. Do not depend on
// C++ dynamic-initializer order across translation units.
extern "C" {
int tp_fast_cpu;
void tp_select_cpu(void){tp_fast_cpu=choose_cpu();}
}
