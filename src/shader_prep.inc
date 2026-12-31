// Included in the generated live renderer. Only prefill the normal cache.
// The draw path still requires a full source match and handles unseen programs.
#include <wchar.h>
static int tp_prepare_source(const wchar_t *bank, const WIN32_FIND_DATAW *info,
                             unsigned *loaded, unsigned *compiled) {
    const wchar_t *name = info->cFileName;
    const u32 stage = name[0];
    const u32 n = info->nFileSizeLow;
    if ((stage != 'V' && stage != 'P') || info->nFileSizeHigh || !n || n > 262144 ||
        (info->dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return 0;
    wchar_t path[MAX_PATH], expected[48];
    int size = swprintf(path, MAX_PATH, L"%ls\\%ls", bank, name);
    if (size < 1 || size >= MAX_PATH) return 0;
    FILE *fp = _wfopen(path, L"rb");
    if (!fp) return 0;
    char *src = (char *)malloc(n + 1);
    int valid = src && fread(src, 1, n, fp) == n && fgetc(fp) == EOF && !ferror(fp);
    fclose(fp);
    if (!valid) { free(src); return 0; }
    src[n] = 0;
    const u64 hash = fnv1a(src, n, 1469598103934665603ull);
    swprintf(expected, 48, L"%lc_%016llX_%08X.hlsl", (wint_t)stage,
             (unsigned long long)hash, n);
    if (wcscmp(expected, name) || memchr(src, 0, n)) { free(src); return 0; }

    shader_blob_cache_t *cache = stage == 'V' ? &g.vs_blobs : &g.ps_blobs;
    ID3DBlob *blob = shader_disk_cache_load(stage, src, n, hash);
    if (blob) {
        ++*loaded;
    } else {
        ID3DBlob *err = NULL;
        HRESULT hr = D3DCompile(src, n, stage == 'V' ? "xvs" : "xps", NULL, NULL,
            "main", stage == 'V' ? "vs_5_0" : "ps_5_0", 0, 0, &blob, &err);
        if (err) err->lpVtbl->Release(err);
        if (FAILED(hr) || !blob) {
            if (blob) blob->lpVtbl->Release(blob);
            free(src);
            return 0;
        }
        ++*compiled;
        shader_disk_cache_store(stage, src, n, hash, blob);
    }
    int inserted = shader_blob_cache_insert(cache, src, n, hash, blob) == SHADER_BLOB_INSERTED;
    blob->lpVtbl->Release(blob);
    free(src);
    return inserted;
}

static void tp_prepare_shaders(void) {
    wchar_t bank[MAX_PATH], pattern[MAX_PATH];
    DWORD size = GetEnvironmentVariableW(L"TP_SHADER_BANK",bank,MAX_PATH);
    if (!size || size >= MAX_PATH) return;
    int length = swprintf(pattern, MAX_PATH, L"%ls\\*.hlsl", bank);
    if (length < 1 || length >= MAX_PATH) return;
    LARGE_INTEGER start, end, hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    unsigned loaded = 0, compiled = 0, ready = 0, failed = 0;
    WIN32_FIND_DATAW entry;
    HANDLE it = FindFirstFileW(pattern, &entry);
    fprintf(stderr, "[tp-prep] begin\n");
    if (it != INVALID_HANDLE_VALUE) {
        do {
            if (tp_prepare_source(bank, &entry, &loaded, &compiled)) ++ready;
            else ++failed;
        } while (FindNextFileW(it, &entry));
        FindClose(it);
    }
    QueryPerformanceCounter(&end);
    fprintf(stderr, "[tp-prep] loaded=%u compiled=%u ready=%u failed=%u ms=%.3f\n",
            loaded, compiled, ready, failed, 1000.0 * (end.QuadPart-start.QuadPart) / hz.QuadPart);
}
