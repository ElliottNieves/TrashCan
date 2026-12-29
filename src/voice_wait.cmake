# Include after delivery.cmake. Timestamp the original PPU MultiStream
# voice stop, callback, and the actual byte tested by the sleep loop.
set(tp_voice_file "${CMAKE_CURRENT_BINARY_DIR}/tp_clock_ppu.cpp")
file(READ "${tp_voice_file}" src)
tp_edit("#include <string.h>" [=[#include <string.h>
#include <stdlib.h>
static inline int64_t tp_voice_stamp(){
    static const char *s=getenv("TP_TRACE_VOICE");
    static const bool enabled=s && !strcmp(s,"1");
    return enabled?tp_stamp():0;
}
#define TP_VNOTE(k,v,l,x) do{if(const int64_t t=tp_voice_stamp())tp_record(t,k,(unsigned)(v),(unsigned)(l),(unsigned)(x));}while(0)
]=])
tp_edit("        @@LOCAL(003,4167,41,64f0dfbd1e994fce)@@" [=[        TP_VNOTE(48,ctx->gpr[30],vm_read64(ctx->gpr[1]+0xC0),ctx->gpr[28]);
        @@LOCAL(003,4167,41,64f0dfbd1e994fce)@@]=])
tp_edit("        @@LOCAL(003,4172,64,99ff25b9037e0e0b)@@" [=[        @@LOCAL(003,4172,64,99ff25b9037e0e0b)@@
        TP_VNOTE(49,ctx->gpr[30],ctx->lr,ctx->gpr[3]);]=])
tp_edit("        @@LOCAL(003,4186,44,b3b9a63336852cf6)@@\n        lv2_syscall(ctx);" [=[        if (!ctx->gpr[31])TP_VNOTE(50,ctx->gpr[30],ctx->gpr[9]+8,ctx->gpr[0]);
        if (((ctx->cr >> 1) & 1)) {
            TP_VNOTE(53,ctx->gpr[30],ctx->gpr[9]+8,ctx->gpr[31]);
            goto loc_0006B000;
        }
        lv2_syscall(ctx);]=])
tp_edit("@@LOCAL(003,4259,38,b6d23054002beba9)@@\n    PPU_MM_SNAP" [=[@@LOCAL(003,4259,38,b6d23054002beba9)@@
    PPU_MM_SNAP
    TP_VNOTE(51,ctx->gpr[3],ctx->lr,ctx->gpr[5]);]=])
tp_edit("        @@LOCAL(003,4313,43,fc2fe54f13aa63ee)@@\n        @@LOCAL(001,18920,44,f3e5df8aae03602d)@@" [=[        {
            const int64_t start=tp_voice_stamp();
            @@LOCAL(003,4313,43,fc2fe54f13aa63ee)@@
            if(start)tp_record(start,52,(unsigned)ctx->gpr[27],(unsigned)ctx->gpr[11]+8,(unsigned)ctx->gpr[5]);
        }
        @@LOCAL(001,18920,44,f3e5df8aae03602d)@@]=])
tp_edit("@@LOCAL(003,4195,13,1d592f540c4123b5)@@" [=[@@LOCAL(003,4195,13,1d592f540c4123b5)@@
        TP_VNOTE(54,ctx->gpr[30],ctx->lr,ctx->gpr[31]);]=])
tp_edit("        @@LOCAL(003,4771,41,df49030426ad960b)@@" [=[        TP_VNOTE(55,ctx->gpr[29],ctx->gpr[11]+8,ctx->gpr[25]);
        @@LOCAL(003,4771,41,df49030426ad960b)@@]=])
file(WRITE "${tp_voice_file}" "${src}")
