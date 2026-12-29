#pragma once
// Match only the two final US focus programs. The source is the translated
// program from this install. Keep both render targets, the game's focus and
// transition constants, and its mask. Replace only the pre-blurred RGB read.
static int tp_lens_variant(unsigned long long hash, unsigned bytes) {
    if (hash==0x72db46e7655bca33ull && bytes==0xf56) return 0;
    if (hash==0x85adb4660fa14b96ull && bytes==0xc27) return 1;
    return -1;
}
enum { TP_LENS_CAP=8192 };
static int tp_build_focus(char *dst, const char *src, int variant) {
    static const char sample[]="rsx_tex[3].Sample(rsx_samp[3], ((input.tc0).xyzw).xy)";
    const char *main_fn=strstr(src,"PSOutput main(PSInput input)");
    const char *tap=strstr(src,sample);
    if (!main_fn || !tap || tap<main_fn || strstr(tap+sizeof(sample)-1,sample)) return 0;
    const char *blend=variant==0?
        "((h[0]).xxxx) * ((h[3]).xyzw) + ((h[2]).xyzw)":
        "((h[2]).wwww) * ((h[0]).xyzw) + ((h[1]).xyzw)";
    const char *mix=strstr(tap,blend);
    if (!mix || strstr(mix+strlen(blend),blend)) return 0;
    if(variant<0 || variant>=2)return 0;
    // Disable the final colour blend, preserving transitions and depth.
    int len=snprintf(dst,TP_LENS_CAP,"%.*s(float4)0%.*s%s%s",
        (int)(tap-src),src,(int)(mix-(tap+sizeof(sample)-1)),tap+sizeof(sample)-1,
        variant==0?"h[2].xyzw":"h[1].xyzw",mix+strlen(blend));
    return len>0 && len<TP_LENS_CAP?len:0;
}
