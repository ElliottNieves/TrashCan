tp_edit("typedef struct {uint64_t id,valid; uint8_t data[81408];} tp_image_cache;" "typedef tp_worker_cache tp_image_cache;")
set(src "#include \"${CMAKE_CURRENT_LIST_DIR}/stage_image.h\"\n${src}")
# Distinguish synchronous jobs from the separate task and audio dispatchers.
tp_edit([=[                              uint32_t job_ea, uint32_t job_desc_size)
{
    if (!image || image_size == 0) return 0;

    uint64_t fp = spu_workload_fingerprint_cached(image, image_size);]=]
[=[                              uint32_t job_ea, uint32_t job_desc_size)
{
    if (!image || image_size == 0) return 0;
    extern int tp_prepare_store(const uint8_t*,unsigned);
    extern int tp_run_prepared(int,spu_lifted_entry_fn,int,uint32_t,uint32_t);
    extern void tp_drop_prepared(int);
    int prepared=tp_prepare_store(image,image_size);
    uint64_t fp=prepared>=0?0xA4084A2A2EE2BFB4ull:spu_workload_fingerprint_cached(image,image_size);]=])
tp_edit("        /* Capped: an unlifted job a title dispatches" "        tp_drop_prepared(prepared);\n        /* Capped: an unlifted job a title dispatches")
tp_edit("    int rc = spu_run_spurs_job(fn, image_id, job_ea, job_desc_size);" "    int rc = tp_run_prepared(prepared,fn,image_id,job_ea,job_desc_size);")
