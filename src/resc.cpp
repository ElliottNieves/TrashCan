// Optional US 01.00 diagnostic. Display the first local RESC source directly.
// This deliberately does not model conversion shaders or output-buffer rotation.
#include "ppu_recomp.h"
#include <cstdio>

extern "C" {
void ps3_hle_register_ctx(uint32_t,const char*,void (*)(ppu_context*));
int32_t cellGcmSetDisplayBuffer(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
void cellGcmSetWaitFlip();
int32_t cellRescSetConvertAndFlip(int32_t);
}

namespace {
constexpr uint32_t bad_argument = 0x80210303;
bool ready = false;

bool main_memory(uint32_t addr, uint32_t size) {
    return addr >= 0x10000 && addr <= 0x30000000U - size;
}

void mode(ppu_context* c) {
    uint32_t id = c->gpr[3], dest = c->gpr[4];
    c->gpr[3] = bad_argument;
    if (id != 2 || !main_memory(dest,4)) return;
    vm_write32(dest,4); // RESC 1280x720
    c->gpr[3] = 0;
}

void surface(ppu_context* c) {
    uint32_t src = c->gpr[3], dest = c->gpr[4];
    c->gpr[3] = bad_argument;
    ready = false;
    if (!main_memory(src,60) || !main_memory(dest,16)) return;
    // PS3 CellGcmSurface, color attachment A. Read guest values in big-endian order.
    const uint32_t layout = vm_read8(src), aa = vm_read8(src+1);
    const uint32_t format = vm_read8(src+2), location = vm_read8(src+4);
    const uint32_t offset = vm_read32(src+8), pitch = vm_read32(src+24);
    const uint32_t w = vm_read16(src+52), h = vm_read16(src+54);
    std::fprintf(stderr,"[probe] RESC surface %ux%u pitch=%u offset=%08X format=%u layout=%u aa=%u location=%u\n",
                 w,h,pitch,offset,format,layout,aa,location);
    if (layout!=1 || aa!=0 || format!=8 || location!=0 || !w || !h || pitch < 4*w ||
        offset + uint64_t(pitch)*h > 0x10000000ULL) return;
    vm_write32(dest,0xa5); // linear A8R8G8B8
    vm_write32(dest+4,pitch);
    vm_write16(dest+8,static_cast<uint16_t>(w));
    vm_write16(dest+10,static_cast<uint16_t>(h));
    vm_write32(dest+12,offset);
    const int32_t rc = cellGcmSetDisplayBuffer(0,offset,pitch,w,h);
    ready = rc == 0;
    c->gpr[3] = static_cast<uint32_t>(rc);
}

void convert(ppu_context* c) {
    // The PS3 passes (command context, source index). Runtime takes just the index.
    const uint32_t index = c->gpr[4];
    c->gpr[3] = (ready && index==0) ? static_cast<uint32_t>(cellRescSetConvertAndFlip(0)) : bad_argument;
}

void wait_flip(ppu_context* c) {
    cellGcmSetWaitFlip();
    c->gpr[3] = 0;
}
}

void tp_enable_resc_probe() {
    ps3_hle_register_ctx(0xd1ca0503,"cellRescVideoOutResolutionId2RescBufferMode",mode);
    ps3_hle_register_ctx(0x01220224,"cellRescGcmSurface2RescSrc",surface);
    ps3_hle_register_ctx(0x25c107e6,"cellRescSetConvertAndFlip",convert);
    ps3_hle_register_ctx(0x0d3c22ce,"cellRescSetWaitFlip",wait_flip);
}

// Only the memory query for this title's original recording profile.
// The probe does not capture video or open any online service.
static void rec_size(ppu_context* c) {
    const uint32_t param = c->gpr[3];
    c->gpr[3] = 0;
    if (!main_memory(param,16)) return;
    const uint32_t video = vm_read32(param), audio = vm_read32(param+4);
    const uint32_t n = vm_read32(param+8), opts = vm_read32(param+12);
    if (video != 0x310 || audio != 2 || n>16 || (n && !main_memory(opts,16*n))) {
        std::fprintf(stderr,"[probe] unrecognized recording profile\n");
        return;
    }
    // RPCS3 cellRecQueryMemSize, MPEG4 quality 3 and AAC. Option 12 reduces the pool.
    bool reduced = false;
    for (uint32_t i=0; i<n; ++i)
        if (vm_read32(opts+16*i) == 12) reduced = vm_read32(opts+16*i+8)!=0;
    const unsigned mib = 6 + 1 - (reduced ? 3 : 0);
    c->gpr[3] = mib * 1024 * 1024;
    std::fprintf(stderr,"[probe] recording pool %u MiB, profile %x, %u options\n",mib,video,n);
}

void tp_enable_recording_query() {
    ps3_hle_register_ctx(0xdbf22bd1,"cellRecQueryMemSize",rec_size);
}

// Snapshot only. Addresses below are specific to the checked ELF and runtime.
// Entry TOC + signed displacement at guest PC 0x71fc0 refers to the graphics state.
void tp_report_fence() {
    uint32_t state = vm_read32(0x910eec);
    if (!main_memory(state,0x3a10)) return;
    char flags[7] = {};
    for (unsigned i=0; i<6; ++i) {
        uint8_t v = vm_read8(state+0x3a04+i);
        flags[i] = v==0 ? '0' : v==1 ? '1' : '?';
    }
    const uint32_t ctx = vm_read32(0x95440c);
    std::fprintf(stderr,"[probe] flags=%s label200=%u label201=%u put=%08X get=%08X current=%08X\n",
                 flags,vm_read32(0x20000c80),vm_read32(0x20000c90),
                 vm_read32(0x20002000),vm_read32(0x20002004),
                 main_memory(ctx,16) ? vm_read32(ctx+8) : 0u);
}

// Initial reports area, before any guest code or frame callbacks run.
// Reference: RPCS3 Emu/Cell/lv2/sys_rsx.cpp, sys_rsx_context_allocate.
// Only the 4 KiB semaphore bank fits the layout reserved by this runtime.
void tp_init_semaphores() {
    constexpr uint32_t initial[] = {0x1337c0d3,0x1337babe,0x1337beef,0x1337f001};
    for (uint32_t word=0; word<1024; ++word)
        vm_write32(0x20000000u + word*4, initial[word%4]);
    std::fprintf(stderr,"[probe] RSX semaphore bank initialized, first=%08X last=%08X\n",
        vm_read32(0x20000000),vm_read32(0x20000ffc));
}
#include <cstring>
#include <cstdlib>
extern "C" int stbi_zlib_decode_noheader_buffer(char*,int,const char*,int);
#include "edge_inflate.h"
#include "task_log.h"
extern "C" unsigned cellGcm_flip_request_count(void);
extern "C" int32_t cellSpursEventFlagSet(void*,uint16_t);

extern "C" int32_t cellSpursCreateTask(void*,void*,void*,void*,uint32_t,uint32_t,uint32_t);
namespace {
thread_local uint32_t edge_queue=0, edge_workers=0;
// Loading trace only. Accumulate time inside synchronous EDGE copies and
// inflates separately from any idle time between submissions.
struct EdgeTime {
    uint32_t counter=0, segments=0;
    uint64_t bytes=0;
    LONGLONG start=0, work=0;
    void add(uint32_t address,uint32_t size,LONGLONG begin,bool done){
        LARGE_INTEGER end;
        QueryPerformanceCounter(&end);
        if(!segments || address!=counter){
            *this={};
            counter=address;
            start=begin;
        }
        ++segments;
        bytes+=size;
        work+=end.QuadPart-begin;
        if(done){
            LARGE_INTEGER hz;
            QueryPerformanceFrequency(&hz);
            if(work>=hz.QuadPart/2000)
                std::fprintf(stderr,"[tp-edge] flip=%u tid=%lu segments=%u bytes=%llu start=%lld end=%lld work_ms=%.3f\n",
                    cellGcm_flip_request_count(),GetCurrentThreadId(),segments,
                    (unsigned long long)bytes,start,end.QuadPart,1000.*work/hz.QuadPart);
            *this={};
        }
    }
};
void edge_attach(ppu_context* c) {
    const uint32_t q=c->gpr[3];
    c->gpr[3]=0x80410902;
    if (edge_queue || !main_memory(q,128) || vm_read32(q+16)!=32 || !vm_read32(q+20)) return;
    edge_queue=q;
    edge_workers=0;
    c->gpr[3]=0;
}
void edge_detach(ppu_context* c) {
    if (!edge_queue || edge_queue!=uint32_t(c->gpr[3])) { c->gpr[3]=0x80410902; return; }
    edge_queue=edge_workers=0;
    c->gpr[3]=0;
}
void create_task(ppu_context* c) {
    auto r=c->gpr;
    if (c->lr==0x19ce8c && uint32_t(r[5])==0x6d2e00) {
        // The six EDGE consumers are serviced inline on the submitting thread.
        // Starting the lifted consumers too would leak WAIT_SIGNAL threads at join.
        if (!edge_queue || edge_workers>=6 || !main_memory(r[4],4) || !main_memory(r[9],4) ||
            vm_read32(r[9])!=edge_queue) { c->gpr[3]=0x80410902; return; }
        vm_write32(r[4],edge_workers++);
        c->gpr[3]=0;
        return;
    }
    auto p=[&](int i){return (void*)uintptr_t(uint32_t(r[i]));};
    c->gpr[3]=uint32_t(cellSpursCreateTask(p(3),p(4),p(5),p(6),r[7],r[8],r[9]));
}
}

// Scoped to the EDGE inflate queue emitted by the verified regional segment loop.
// Dispatch jobs synchronously. Never complete a request with a short decode.
static void edge_push(ppu_context* c) {
    const uint32_t q=c->gpr[3], d=c->gpr[4];
    c->gpr[3]=0x80410902;
    if (c->lr!=0x19ccf4 || !main_memory(d,32) || !main_memory(q,128) ||
        vm_read32(q+16)!=32 || q!=edge_queue || !edge_workers || c->gpr[5]!=3) {
        std::fprintf(stderr,"[edge] unsupported queue %08X at %08X\n",q,unsigned(c->lr));
        return;
    }
    const auto src=vm_read32(d), dst=vm_read32(d+4), n=vm_read32(d+8);
    const auto size=vm_read32(d+12), token=vm_read32(d+16), event=vm_read32(d+20);
    const auto bits=vm_read16(d+24);
    const auto count=token & ~1u;
    static unsigned seq=0;
    if (++seq<8)
        std::fprintf(stderr,"[edge] %08X -> %08X len=%u size=%u token=%08X event=%08X bits=%04X other=%04X %08X\n",
          src,dst,n,size,token,event,bits,vm_read16(d+26),vm_read32(d+28));
    if (!n || !size || n>65536 || size>65536 || !main_memory(src,n) || !main_memory(dst,size)
        || !main_memory(count,4) || (count&3) || !main_memory(event,128) || !bits) return;
    const auto remaining=vm_read32(count);
    if(!remaining)return;
    char output[65536];
    static const bool trace=std::getenv("TP_TIMELINE")!=nullptr;
    LARGE_INTEGER begin;
    if(trace)QueryPerformanceCounter(&begin);
    if (token&1) {
        const bool initial=remaining==uint32_t(c->gpr[22]) && dst==uint32_t(c->gpr[21]);
        const char *result=tp_edge_decode(output,size,src,n,remaining,initial);
        if(!result)return;
        std::memcpy(vm_base+dst,result,size);
    } else {
        if (n!=size) return;
        std::memmove(vm_base+dst,vm_base+src,n);
    }
    auto left=vm_read32(count)-1;
    if(trace){
        static thread_local EdgeTime batch;
        batch.add(count,size,begin.QuadPart,!left);
    }
    vm_write32(count,left);
    c->gpr[3]=0;
    if (!left) {
        if (tp_write_task_log())
            std::fprintf(stderr,"[edge] completed through segment %u\n",seq);
        c->gpr[3]=uint32_t(cellSpursEventFlagSet((void*)uintptr_t(event),bits));
    }
}
void tp_enable_edge() {
    ps3_hle_register_ctx(0xbeb600ac,"cellSpursCreateTask",create_task);
    ps3_hle_register_ctx(0x1656d49f,"cellSpursLFQueueAttachLv2EventQueue",edge_attach);
    ps3_hle_register_ctx(0x73e06f91,"cellSpursLFQueueDetachLv2EventQueue",edge_detach);
    ps3_hle_register_ctx(0x8a85674d,"_cellSpursLFQueuePushBody",edge_push);
}

#include "input.inc"
#include "font.inc"
#include "renderer.inc"
