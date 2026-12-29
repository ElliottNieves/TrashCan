// Included in the generated live renderer. Only prefill the normal cache.
// The draw path still requires a full source match and handles unseen programs.
static int tp_prepare_source(const char *bank, const WIN32_FIND_DATAA *info,
                             unsigned *loaded, unsigned *compiled) {
    const char *name = info->cFileName;
    const u32 stage = (unsigned char)name[0];
    const u32 n = info->nFileSizeLow;
    if ((stage != 'V' && stage != 'P') || info->nFileSizeHigh || !n || n > 262144 ||
        (info->dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return 0;
    char path[MAX_PATH], expected[48];
    int size = snprintf(path, sizeof(path), "%s\\%s", bank, name);
    if (size < 1 || size >= MAX_PATH) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    char *src = (char *)malloc(n + 1);
    int valid = src && fread(src, 1, n, fp) == n && fgetc(fp) == EOF && !ferror(fp);
    fclose(fp);
    if (!valid) { free(src); return 0; }
    src[n] = 0;
    const u64 hash = fnv1a(src, n, 1469598103934665603ull);
    snprintf(expected, sizeof(expected), "%c_%016llX_%08X.hlsl", (char)stage,
             (unsigned long long)hash, n);
    if (strcmp(expected, name) || memchr(src, 0, n)) { free(src); return 0; }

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
    const char *bank = getenv("TP_SHADER_BANK");
    if (!bank || !*bank) return;
    char pattern[MAX_PATH];
    int length = snprintf(pattern, sizeof(pattern), "%s\\*.hlsl", bank);
    if (length < 1 || length >= MAX_PATH) return;
    LARGE_INTEGER start, end, hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    unsigned loaded = 0, compiled = 0, ready = 0, failed = 0;
    WIN32_FIND_DATAA entry;
    HANDLE it = FindFirstFileA(pattern, &entry);
    fprintf(stderr, "[tp-prep] begin\n");
    if (it != INVALID_HANDLE_VALUE) {
        do {
            if (tp_prepare_source(bank, &entry, &loaded, &compiled)) ++ready;
            else ++failed;
        } while (FindNextFileA(it, &entry));
        FindClose(it);
    }
    QueryPerformanceCounter(&end);
    fprintf(stderr, "[tp-prep] loaded=%u compiled=%u ready=%u failed=%u ms=%.3f\n",
            loaded, compiled, ready, failed, 1000.0 * (end.QuadPart-start.QuadPart) / hz.QuadPart);
}
