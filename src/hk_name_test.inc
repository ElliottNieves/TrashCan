#include <algorithm>
#include <chrono>
#include <cstdlib>
#undef vm_read8
#undef vm_read32
#undef vm_read64
@@LOCAL(000,269,17,8a45f01e4671f9cc)@@

alignas(64) static uint8_t arena[524288];
static unsigned char bits[sizeof(arena)/1024];
static unsigned reads,writes;
extern "C" {
    uint8_t *vm_base=arena;
    int vm_inline_ok=1,vm_inline_st_ok=1;
    uint32_t ppu_vm_size=sizeof(arena),ppu_hle_inject_base=0;
    uint32_t g_barrier_sync_watch,g_null_sweep_hi;
    const unsigned char* g_spu_coh_bits=bits;
    PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
    uint8_t vm_read8(uint64_t a){++reads;return arena[uint32_t(a)];}
    uint32_t vm_read32(uint64_t a){++reads;uint32_t v;memcpy(&v,arena+uint32_t(a),4);return __builtin_bswap32(v);}
    uint64_t vm_read64(uint64_t a){++reads;uint64_t v;memcpy(&v,arena+uint32_t(a),8);return __builtin_bswap64(v);}
    void vm_write64(uint64_t a,uint64_t v){++writes;v=__builtin_bswap64(v);memcpy(arena+uint32_t(a),&v,8);}
}
static void trap(void*){std::abort();}
template<int direct> static inline void step(ppu_context* ctx){
    if constexpr(direct==2)tp_combined_1836a0(ctx);
    else if constexpr(direct)tp_call_1836a0(ctx);
    else func_00198410(ctx);
    DRAIN_TRAMPOLINE(ctx);
}
static constexpr uint32_t stack_ea=0x20728;
static void set(ppu_context& c,unsigned a,unsigned b){
    c.gpr[1]=stack_ea-0x28;
    c.gpr[2]=0x10400;
    c.gpr[3]=a;
    c.gpr[4]=b;
}
template<int direct> static double bench(unsigned n){
    ppu_context c={};
    const auto ppu_mm_take_for_timing=ppu_mm_take();
    auto begin=std::chrono::steady_clock::now();
    for(unsigned i=0;i<n;i++){
        set(c,0x48000,0x49000+(i&63)*128);
        step<direct>(&c);
        c.gpr[2]=vm_read64_mm(&ppu_mm_take_for_timing,stack_ea);
    }
    return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-begin).count()/n;
}
int main(){
    vm_write64(0x10400+0x20000-2584+0x6848,0x7f7f7f7f7f7f7f7full);
    bits[stack_ea>>10]=1u<<((stack_ea>>7)&7);
    unsigned n=0;
    for(unsigned k=0;k<16384;k++){
        vm_inline_ok=k%5!=0;
        vm_inline_st_ok=k%7!=0;
        g_barrier_sync_watch=k%13==0;
        g_spu_coh_bits=(k%11==0)?bits:nullptr;
        ppu_context x={},y;
        auto a=0x48000+(k&7),b=0x48800+((k>>3)&7);
        auto len=(k>>6)&127;
        for(unsigned j=0;j<len;j++)arena[a+j]=arena[b+j]=uint8_t(1+(j*17+k)%255);
        arena[a+len]=arena[b+len]=0;
        if(len && k%3)arena[b+((k>>2)%len)]^=0x82;
        x.cr=k*0x87C3109Du;x.xer=k<<30;
        set(x,a,b);memcpy(&y,&x,sizeof x);
        memset(arena+stack_ea,0xa5,8);writes=reads=0;g_trampoline_fn=trap;
        step<false>(&x);
        uint64_t saved;memcpy(&saved,arena+stack_ea,8);
        const unsigned nr=reads,nw=writes;
        memset(arena+stack_ea,0xa5,8);writes=reads=0;g_trampoline_fn=trap;
        step<true>(&y);
        if(memcmp(&x,&y,sizeof x)||memcmp(arena+stack_ea,&saved,8)||nr!=reads||nw!=writes||g_trampoline_fn)
            return fprintf(stderr,"Diverged at %u\n",k),1;
        memset(arena+stack_ea,0xa5,8);writes=reads=0;g_trampoline_fn=trap;
        y={};y.cr=k*0x87C3109Du;y.xer=k<<30;set(y,a,b);
        step<2>(&y);
        if(memcmp(&x,&y,sizeof x)||memcmp(arena+stack_ea,&saved,8)||nr!=reads||nw!=writes||g_trampoline_fn)
            return fprintf(stderr,"Combined diverged at %u\n",k),1;
        ++n;
    }
    printf("Verified %u contexts, stack and hook counts\n",n);
    g_spu_coh_bits=bits;memset(bits,0,sizeof bits);
    vm_inline_ok=vm_inline_st_ok=1;g_barrier_sync_watch=0;
    memcpy(arena+0x48000,"take_000",9);
    for(int i=0;i<64;i++)sprintf((char*)arena+0x49000+128*i,"%s_%03d",i%3?"name":"take",i);
    double a[11],b[11],d[11];
    for(unsigned j=0;j<11;++j){
        auto count=1000000u;
        if(j%3==0)d[j]=bench<2>(count);
        if(j%2){a[j]=bench<false>(count);b[j]=bench<true>(count);}
        else{b[j]=bench<true>(count);a[j]=bench<false>(count);}
        if(j%3!=0)d[j]=bench<2>(count);
    }
    std::sort(d,d+11);
    std::sort(a,a+11);std::sort(b,b+11);
    printf("Median ns per lookup, indirect %.3f, direct %.3f, combined %.3f\n",a[5],b[5],d[5]);
}
