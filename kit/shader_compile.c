/* Build-only helper. Compile the same checked inputs as the game's warmup
 * pass. No includes, driver or display. A zero length leaves that program
 * to normal renderer startup. */
#include <windows.h>
#include <d3dcompiler.h>
#include <fcntl.h>
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pD3DCompile system_compile;
#define D3DCompile system_compile
#include "../src/shader_registers.inc"
#undef D3DCompile

int main(void) {
    static char source[262145];
    HMODULE dll = LoadLibraryExW(D3DCOMPILER_DLL_W, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll || !(system_compile = (pD3DCompile)GetProcAddress(dll, "D3DCompile")))
        return 1;
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 || _setmode(_fileno(stdout), _O_BINARY) < 0)
        return 1;
    for (;;) {
        const int stage = getchar();
        if (stage == EOF) return ferror(stdin) || fflush(stdout);
        uint32_t n;
        if ((stage != 'V' && stage != 'P') || fread(&n, sizeof(n), 1, stdin) != 1 ||
            n < 1 || n >= sizeof(source) || fread(source, 1, n, stdin) != n ||
            memchr(source, 0, n)) return 1;
        source[n] = 0;
        ID3DBlob *blob = NULL;
        const HRESULT hr = tp_compile_raw(source, n, stage == 'V' ? "xvs" : "xps",
            NULL, NULL, "main", stage == 'V' ? "vs_5_0" : "ps_5_0", 0, 0, &blob, NULL);
        const SIZE_T bytes = SUCCEEDED(hr) && blob ? blob->lpVtbl->GetBufferSize(blob) : 0;
        const uint32_t size = bytes <= 4194304 ? (uint32_t)bytes : 0;
        const int ok = fwrite(&size, sizeof(size), 1, stdout) == 1 &&
            (!size || fwrite(blob->lpVtbl->GetBufferPointer(blob), 1, size, stdout) == size);
        if (blob) blob->lpVtbl->Release(blob);
        if (!ok) return 1;
    }
}
