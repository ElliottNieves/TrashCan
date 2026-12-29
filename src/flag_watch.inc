// Learn addresses from US 01.00 loop registers without reading guest memory.
// Record the first few objects per family. Never act on or modify a flag.
extern "C" const bool tp_flag_trace=getenv("TP_STALLS")!=nullptr;
// Track only the original PPU sleep call. The destructor runs on each
// return path. Other requests never change the wait count.
struct TpPatchWait {
    bool entered;
    explicit TpPatchWait(bool polling):entered(false){
        if(!polling)return;
        static const bool enabled=[] {
            const char* value=getenv("TP_PATCH_WAKE");
            return value && value[0]=='w';
        }();
        if(enabled){tp_patch_wait(1);entered=true;}
    }
    ~TpPatchWait(){if(entered)tp_patch_wait(0);}
};
static std::atomic<uint32_t> tp_flag_base[3][8]{};
static void tp_watch_sleep(ppu_context* ctx) {
    if(!tp_stamp())return;
    unsigned family,base;
    if(ctx->lr==0x72420 && ctx->gpr[3]==50){
        family=0;base=(uint32_t)ctx->gpr[10]+0x3a04;
    }else if((ctx->lr==0x43ac0 || ctx->lr==0x43afc) && ctx->gpr[3]==500){
        family=1;base=(uint32_t)ctx->gpr[31]+0xc0;
    }else if((ctx->lr==0x43144 || ctx->lr==0x43f84) && ctx->gpr[3]==500){
        family=2;base=(uint32_t)ctx->gpr[31]+0x9e0;
    }else return;
    if(base<0x10000 || base>0x30000000)return;
    for(auto& addr:tp_flag_base[family]){
        auto old=addr.load(std::memory_order_relaxed);
        if(old==base)return;
        if(!old && addr.compare_exchange_strong(old,base)){
            tp_record(tp_stamp(),18,base,family,(unsigned)ctx->lr);
            return;
        }
        if(old==base)return;
    }
}
extern "C" __declspec(noinline) void tp_note_store(uint32_t address,uint8_t value){
    void* pc=__builtin_return_address(0);
    auto t=tp_stamp();
    if(!t)return;
    const unsigned bytes[]={6,3,1};
    for(unsigned group=0;group<3;group++){
        for(auto& item:tp_flag_base[group]){
            auto base=item.load(std::memory_order_relaxed);
            if(!base)break;
            if(address-base>=bytes[group])continue;
            static const auto module=(uintptr_t)GetModuleHandleW(nullptr);
            tp_record(t,19,address,(unsigned)((uintptr_t)pc-module),value);
            return;
        }
    }
}
