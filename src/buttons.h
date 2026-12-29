#pragma once
#include <windows.h>
#include <Xinput.h>
#include <cstdint>

namespace tp_pad {
// The render loop often goes 150+ ms between guest input reads.
// Save a rising edge until the next fresh packet. Never replay a held
// button on release or carry a press across focus changes or loading.
struct Buttons {
    uint16_t held=0, pending=0;
    ULONGLONG press[16]{};
    void sample(uint16_t now, ULONGLONG ms) {
        uint16_t down=now & ~held;
        for (unsigned i=0;i<16;++i)
            if (down & (1u<<i)) press[i]=ms;
        pending |= down;
        held=now;
    }
    uint16_t consume(ULONGLONG ms) {
        uint16_t result=held;
        for (unsigned i=0;i<16;++i)
            if ((pending & (1u<<i)) && ms-press[i]<=350) result |= 1u<<i;
        pending=0;
        return result;
    }
};
inline uint16_t xbuttons(const XINPUT_GAMEPAD& g) {
    const WORD b=g.wButtons;
    return uint16_t(((b & 1)<<4) | ((b & 6)<<5) | ((b & 8)<<2) | ((b & 0x20)>>5) | ((b & 0x10)>>1) |
        ((b & 0xc0)>>5) | ((b & 0x300)<<2) |
        ((b & 0x1000)<<2) | (b & 0x2000) | ((b & 0x4000)<<1) | ((b & 0x8000)>>3) |
        (g.bLeftTrigger>30 ? 0x100 : 0) | (g.bRightTrigger>30 ? 0x200 : 0));
}
constexpr int keys[16]={VK_TAB,'C','V',VK_RETURN,VK_UP,VK_RIGHT,VK_DOWN,VK_LEFT,
                        '1','2','Q','W','S','X','Z','A'};
constexpr unsigned pressure[12]={5,7,4,6,12,13,14,15,10,11,8,9};
}

