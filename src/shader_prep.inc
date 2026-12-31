// Included in the generated live renderer. Only prefill the normal cache.
// The draw path still requires a full source match and handles unseen programs.
#include <wchar.h>

// Keep cache access, logging and publication on the renderer thread. Workers
// own one validated HLSL buffer each and only run the ordinary compiler.
typedef struct {
    char *src;
    u32 stage, length;
    u64 hash;
    ID3DBlob *blob;
    PTP_WORK work;
    int miss, timing;
    HRESULT hr;
    LARGE_INTEGER start, end;
} tp_prep_job;

static void CALLBACK tp_prep_compile(PTP_CALLBACK_INSTANCE instance, void *arg, PTP_WORK work) {
    (void)instance;
    (void)work;
    tp_prep_job *job = arg;
    ID3DBlob *err = NULL;
    const int vertex = job->stage == 'V';
    if (job->timing) QueryPerformanceCounter(&job->start);
    job->hr = tp_compile_raw(job->src, job->length, vertex ? "xvs" : "xps", NULL,
                              NULL, "main", vertex ? "vs_5_0" : "ps_5_0", 0, 0, &job->blob, &err);
    if (job->timing) QueryPerformanceCounter(&job->end);
    if (err) err->lpVtbl->Release(err);
}

static unsigned tp_prep_width(void) {
    DWORD_PTR mask, system;
    if (getenv("TP_PREP_SERIAL") || !GetProcessAffinityMask(GetCurrentProcess(), &mask, &system))
        return 1;
    unsigned cpus = 0;
    for (; mask; mask &= mask - 1) ++cpus;
    return cpus >= 8 ? 4 : cpus >= 6 ? 3 : cpus >= 4 ? 2 : 1;
}

static int tp_prepare_source(const wchar_t *bank, const WIN32_FIND_DATAW *info,
                             tp_prep_job *job, int parallel) {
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

    *job = (tp_prep_job){.src=src, .length=n, .stage=stage, .hash=hash};
    job->blob = shader_disk_cache_load(stage, src, n, hash);
    if (!job->blob) {
        job->miss = 1;
        job->timing = getenv("TP_SHADER_TIMING") != NULL;
        if (parallel) job->work = CreateThreadpoolWork(tp_prep_compile, job, NULL);
        if (job->work) SubmitThreadpoolWork(job->work);
        else tp_prep_compile(NULL, job, NULL);
    }
    return 1;
}

static int tp_prep_publish(tp_prep_job *job, unsigned *loaded, unsigned *compiled) {
    if (job->work) {
        WaitForThreadpoolWorkCallbacks(job->work, FALSE);
        CloseThreadpoolWork(job->work);
    }
    if (job->timing)
        tp_shader_cost(job->stage == 'V' ? "xvs" : "xps", job->start, job->end, job->hr);
    int inserted = 0;
    if (SUCCEEDED(job->hr) && job->blob) {
        if (job->miss) {
            ++*compiled;
            shader_disk_cache_store(job->stage, job->src, job->length, job->hash, job->blob);
        } else ++*loaded;
        shader_blob_cache_t *cache = job->stage == 'V' ? &g.vs_blobs : &g.ps_blobs;
        inserted = shader_blob_cache_insert(cache, job->src, job->length, job->hash,
                                            job->blob) == SHADER_BLOB_INSERTED;
    }
    if (job->blob) job->blob->lpVtbl->Release(job->blob);
    free(job->src);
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
    const unsigned width = tp_prep_width();
    tp_prep_job jobs[4];
    unsigned head = 0, pending = 0;
    fprintf(stderr, "[tp-prep] begin lanes=%u\n", width);
    if (it != INVALID_HANDLE_VALUE) {
        do {
            if (pending == width) {
                if (tp_prep_publish(&jobs[head], &loaded, &compiled)) ++ready;
                else ++failed;
                head = (head + 1) % width;
                --pending;
            }
            if (tp_prepare_source(bank, &entry, &jobs[(head + pending) % width], width > 1))
                ++pending;
            else ++failed;
        } while (FindNextFileW(it, &entry));
        FindClose(it);
    }
    while (pending) {
        if (tp_prep_publish(&jobs[head], &loaded, &compiled)) ++ready;
        else ++failed;
        head = (head + 1) % width;
        --pending;
    }
    QueryPerformanceCounter(&end);
    fprintf(stderr, "[tp-prep] loaded=%u compiled=%u ready=%u failed=%u ms=%.3f\n",
            loaded, compiled, ready, failed, 1000.0 * (end.QuadPart-start.QuadPart) / hz.QuadPart);
}
