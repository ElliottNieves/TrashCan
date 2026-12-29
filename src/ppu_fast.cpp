#include "ppu_sse.h"
using namespace tp_vector;
template<Op op> static inline void select_op(void*d,const void*a,const void*b,const void*c,unsigned v){
#ifdef TP_CPU_DISPATCH
    if(!tp_fast_cpu){run_sse<op>(d,a,b,c,v);return;}
#endif
    run<op>(d,a,b,c,v);
}
extern "C" void tp_add(void*d,const void*a,const void*b,unsigned v){select_op<Add>(d,a,b,nullptr,v);}
extern "C" void tp_sub(void*d,const void*a,const void*b,unsigned v){select_op<Sub>(d,a,b,nullptr,v);}
extern "C" void tp_madd(void*d,const void*a,const void*b,const void*c,unsigned v){select_op<Madd>(d,a,b,c,v);}
extern "C" void tp_nmsub(void*d,const void*a,const void*b,const void*c,unsigned v){select_op<Nmsub>(d,a,b,c,v);}

