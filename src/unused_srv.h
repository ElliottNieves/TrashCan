#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <stdint.h>
#include <string.h>

/* Only final PS sources verified against the US 01.00 shader bank.
 * The depth cutout samples t0. These seven material variants use at most
 * t0..t2. Bits below identify only the specific slots eligible for removal.
 * Check bytes once on PSO construction, before the warm/cold blob lookup. */
static unsigned tp_unused_source(const char *source, unsigned length)
{
    static const struct { unsigned size, removable; const char *sha256; } pins[] = {
        {1005, 10, "8BDA4301C6B04CA84472A25938FA91483B17C87F35B26ED6D58A18A3CBB6122E"},
        {5078,  8, "CB18F5C8233D61D3D87A82ECDC2786CBF886D07057E6B7554451FF1446D6C2D2"},
        {6017,  8, "237B1662868479DBD04E1F43997DB906C5CDD3685E146C945FC82289B3F5014D"},
        {7661,  8, "D4E18003381D80831BEFDC6434F289F0D7729A6C5CB7076BC1B135C85CC21F5F"},
        {8485,  8, "B5B91825E21D5F8124D290B531BBB0C870B62C0425563D57E5583B65AC8F99BB"},
        {6324,  8, "D1771D6B2371EE07A29B2A6AD414C8C31F9CE6F8F51D1F611388E723F9877EA6"},
        {6295,  8, "DF2EF10CACDF12B816E674D6042CE228A38814F1ACBEB0BA13BA11B94269C5DB"},
        {8444,  8, "4C238E38B6C8C25E368AEB58D69701B0F28B5919CEF3A8F136CC75B0AECE0777"},
    };
    if (!source) return 0;
    for (unsigned i = 0; i < sizeof(pins)/sizeof(pins[0]); ++i) {
        if (pins[i].size != length) continue;
        BCRYPT_ALG_HANDLE alg = NULL;
        BCRYPT_HASH_HANDLE hash = NULL;
        unsigned char digest[32];
        int ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
                 BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) >= 0 &&
                 BCryptHashData(hash, (PUCHAR)source, length, 0) >= 0 &&
                 BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
        if (!ok) return 0;
        static const char hex[] = "0123456789ABCDEF";
        for (unsigned k = 0; k < sizeof(digest); ++k)
            if (pins[i].sha256[2*k] != hex[digest[k] >> 4] ||
                pins[i].sha256[2*k+1] != hex[digest[k] & 15]) { ok = 0; break; }
        if (ok) return pins[i].removable;
    }
    return 0;
}

/* Only a direct full-size local color view, after all normal CPU texture,
 * depth, window and feedback decisions. The unit remains bound to white. */
static int tp_unused_alias(unsigned removable, unsigned unit, unsigned offset,
                           unsigned format, unsigned w, unsigned h)
{
    if (unit == 1 && (removable & 2))
        return (offset == 0x08979000 || offset == 0x085b9000) &&
               format == 0xba && w == 640 && h == 360;
    if (unit == 3 && (removable & 8))
        return offset == 0x06c79000 && format == 0xa5 && w == 960 && h == 540;
    return 0;
}
