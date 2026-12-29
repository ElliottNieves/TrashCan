// The two eastern players request a Windows-31J -> UTF-8 converter.
// Their five-argument ABI passes the converter ID and two BE byte counts.
// Use the Windows code page directly, independent of the host locale.
#pragma once
#include <windows.h>
#include <vector>
#include <atomic>

namespace tp_text {
constexpr uint32_t cp932_to_utf8 = 24u << 16;
static void converter(ppu_context *c) {
    c->gpr[3] = uint32_t(c->gpr[3]) == 24 && uint32_t(c->gpr[4]) == 0
              ? cp932_to_utf8 : UINT32_MAX;
}

static void convert(ppu_context *c) {
    if (uint32_t(c->gpr[3]) != cp932_to_utf8) {
        c->gpr[3] = 3;  // unknown converter
        return;
    }
    const uint32_t src=c->gpr[4], in=c->gpr[5], dst=c->gpr[6], out=c->gpr[7];
    c->gpr[3] = 1; // invalid source
    // The eastern caller keeps both lengths in its high PPU stack
    // frame. Never accept the entire stack reservation as readable.
    const uint32_t sp=c->gpr[1];
    const bool frame=sp>=0xd0000000 && sp<=0xdfffff80 &&
                     in==sp+0x70 && out==sp+0x74;
    if (!frame && (!main_memory(in,4) || !main_memory(out,4))) return;
    const uint32_t size=vm_read32(in), capacity=vm_read32(out);
    if (!size) {
        vm_write32(out,0);
        c->gpr[3]=0;
        return;
    }
    if (size>1024*1024 || !main_memory(src,size)) return;
    const char *bytes=reinterpret_cast<const char *>(vm_base+src);
    std::vector<wchar_t> text(size);
    const int chars=MultiByteToWideChar(932,MB_ERR_INVALID_CHARS,bytes,int(size),
                                        text.data(),int(size));
    if (!chars) return;
    const int needed=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),chars,
                                         nullptr,0,nullptr,nullptr);
    if (!needed) return;
    if (dst) {
        if (capacity<uint32_t(needed) || !main_memory(dst,uint32_t(needed))) {
            c->gpr[3]=2; // exhausted, leave the caller's buffers untouched
            return;
        }
        if (WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),chars,
                reinterpret_cast<char *>(vm_base+dst),needed,nullptr,nullptr)!=needed) return;
    }
    vm_write32(out,uint32_t(needed));
    c->gpr[3]=0;
    static std::atomic<bool> announced{false};
    if (dst && !announced.exchange(true)) std::fprintf(stderr,"[tp-text] CP932 to UTF-8 active\n");
}
} // namespace tp_text
