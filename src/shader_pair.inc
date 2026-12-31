#if !defined(YZ_PERF_PROFILE)
// One outstanding compile at most. The worker borrows immutable HLSL until
// the renderer joins it. It never reads renderer state or touches a cache.
typedef struct {
    const char *source;
    u32 length;
    int timed;
    LARGE_INTEGER start, end;
    HRESULT hr;
    ID3DBlob *code, *errors;
} tp_vertex_compile;

static void CALLBACK tp_compile_vertex(PTP_CALLBACK_INSTANCE instance, void *arg, PTP_WORK work) {
    (void)instance;
    (void)work;
    tp_vertex_compile *job = arg;
    if (job->timed) QueryPerformanceCounter(&job->start);
    job->hr = tp_compile_raw(job->source, job->length, "xvs", NULL, NULL, "main",
                           "vs_5_0", 0, 0, &job->code, &job->errors);
    if (job->timed) QueryPerformanceCounter(&job->end);
}

static int tp_shader_pair(const char *vs, u32 nv, const char *ps, u32 np, u64 hash,
                          ID3DBlob **vertex, ID3DBlob **pixel) {
    const char *legacy = getenv("TP_LEGACY_SHADER_PAIR");
    if (legacy && !strcmp(legacy, "1")) return 0;
    tp_vertex_compile job = {.source=vs, .length=nv, .timed=getenv("TP_SHADER_TIMING") != NULL};
    PTP_WORK work = CreateThreadpoolWork(tp_compile_vertex, &job, NULL);
    if (!work) return 0;
    SubmitThreadpoolWork(work);

    int seen = 0;
    ID3DBlob *code = shader_blob_cache_find(&g.ps_blobs, ps, np, hash, NULL, &seen);
    const int memory_miss = !code;
    if (memory_miss) code = shader_disk_cache_load('P', ps, np, hash);
    const int need_compile = !code;
    ID3DBlob *errors = NULL;
    HRESULT hr = S_OK;
    if (need_compile)
        hr = D3DCompile(ps, np, "xps", NULL, NULL, "main", "ps_5_0", 0, 0, &code, &errors);

    WaitForThreadpoolWorkCallbacks(work, FALSE);
    CloseThreadpoolWork(work);
    if (job.timed) tp_shader_cost("xvs", job.start, job.end, job.hr);
    if (job.errors) job.errors->lpVtbl->Release(job.errors);
    if (errors) errors->lpVtbl->Release(errors);
    if (FAILED(job.hr) || !job.code || FAILED(hr) || !code) {
        // Retry serially so vertex errors still take precedence and a good
        // vertex is still cached if only the pixel shader failed.
        if (job.code) job.code->lpVtbl->Release(job.code);
        if (code) code->lpVtbl->Release(code);
        return 0;
    }
    if (need_compile) shader_disk_cache_store('P', ps, np, hash, code);
    if (memory_miss) shader_blob_cache_insert_accounted(&g.ps_blobs, ps, np, hash, code, 'P', seen);
    *vertex = job.code;
    *pixel = code;
    return 1;
}
#endif
