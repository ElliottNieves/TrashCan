#pragma once
/* The RSX and SPU exchange linear 256x256 X,Y,Z,W grids in main memory.
 * Preserve every binary16 bit, including negative velocities and HDR values.
 * Each half is big-endian on the guest. The channel order already matches
 * DXGI_FORMAT_R16G16B16A16_FLOAT. The same swap works for the return trip. */
#include <tmmintrin.h>

static void tp_fluid_swap16(u8 *dst, const u8 *src, u32 bytes)
{
    const __m128i order = _mm_setr_epi8(1,0,3,2,5,4,7,6,9,8,11,10,13,12,15,14);
    while (bytes >= 16) {
        const __m128i v = _mm_loadu_si128((const __m128i *)src);
        _mm_storeu_si128((__m128i *)dst, _mm_shuffle_epi8(v, order));
        src += 16;
        dst += 16;
        bytes -= 16;
    }
    while (bytes >= 2) {
        const u8 hi = src[0];
        dst[0] = src[1];
        dst[1] = hi;
        src += 2;
        dst += 2;
        bytes -= 2;
    }
}

