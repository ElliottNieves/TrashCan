/* Local setup helper. Reads bounded programs from shader_bank.py on stdin.
 * Returns HLSL only. The renderer owns compiler options and both caches. */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "rsx_vp_decompiler.h"
#include "rsx_fp_decompiler.h"

int main(void) {
    static uint8_t code[8192];
    static char text[262144];
    if (_setmode(_fileno(stdin),_O_BINARY)<0 || _setmode(_fileno(stdout),_O_BINARY)<0)
        return 1;
    for (;;) {
        int stage = getchar();
        if (stage == EOF) return ferror(stdin) || fflush(stdout);
        int ctrl = getchar();
        uint32_t size, constants = 0;
        if ((stage != 'P' && stage != 'V') || (ctrl != 0 && ctrl != 64) ||
            fread(&size,sizeof(size),1,stdin)!=1 || !size || size%16 || size>sizeof(code) ||
            fread(code,1,size,stdin)!=size) return 1;
        int ok = 0;
        if (stage == 'V' && rsx_vp_program_size_instrs(code,size)*16 == size)
            ok = rsx_vp_decompile_compact_ex(code,size,0,0xffff,text,sizeof(text));
        if (stage == 'P' && rsx_fp_program_size(code,size) == size)
            ok = rsx_fp_decompile_buffered_ex(code,size,ctrl,0,text,sizeof(text),&constants);
        uint32_t n = ok > 0 ? (uint32_t)strlen(text) : 0;
        if (fwrite(&n,sizeof(n),1,stdout)!=1 || fwrite(text,1,n,stdout)!=n) return 1;
    }
}
