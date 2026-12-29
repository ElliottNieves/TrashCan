# Add an explicit slot parameter only to the local implementation. Other
# callers retain the original entry point and allocate inside the runner.
tp_edit("int spu_run_spurs_job(spu_lifted_entry_fn entry," "#include \"${CMAKE_CURRENT_LIST_DIR}/stage_store.inc\"\nint tp_run_prepared(int prepared,spu_lifted_entry_fn entry,")
tp_edit("    if (!entry || !job_ea) return -1;" "    if (!entry || !job_ea) {tp_drop_prepared(prepared);return -1;}")
tp_edit("    if (!size_bin || size_bin > SPU_LS_SIZE) {" [=[
    if(prepared>=0 && (size_bin!=81408 || ea_bin!=0x664d80 || image_id!=309104537 || tp_private_job)){
        tp_drop_prepared(prepared);
        prepared=-1;
    }
    if (!size_bin || size_bin > SPU_LS_SIZE) {]=])
tp_edit("int tp_slot=tp_private_job?-1:tp_acquire_store();" "int tp_slot=prepared>=0?prepared:tp_private_job?-1:tp_acquire_store();")
tp_edit("    memcpy(ls, vm_base + ea_bin, size_bin);" "    if(prepared<0)memcpy(ls, vm_base + ea_bin, size_bin);")
tp_edit("    if(!tp_work)tp_reset_for_image(tp_ctx,size_bin);" [=[
    _Static_assert(ALIGN1024(TP_STAGE_IMAGE_BYTES)==TP_STAGE_INPUT,"stage IO origin");
    tp_stage_input tp_pending={0};
    if(prepared>=0)tp_pending=tp_reset_prepared(tp_ctx,n_cache,tp_water_current!=NULL);
    else if(!tp_work)tp_reset_for_image(tp_ctx,size_bin);]=])
tp_edit("        if(tp_work && (sz&15u))tp_grid_input_pad(ls,io_cur+sz);" [=[
        if(tp_pending.check)tp_stage_record_input(tp_pending.check,ls,io_cur,sz);
        if((tp_work || tp_pending.deferred) && (sz&15u))tp_grid_input_pad(ls,io_cur+sz);]=])
tp_edit("    if(tp_work)tp_finish_grid_input(tp_work,io_ls,io_cur);" [=[
    if(tp_work)tp_finish_grid_input(tp_work,io_ls,io_cur);
    if(tp_pending.deferred)tp_finish_stage_input(tp_pending,ls,io_cur);]=])
tp_edit("if (!tp_private_job || tp_ctx->coh_listed || tp_ctx->coh_live_counted) spu_coh_unregister(tp_ctx);"
        "if (tp_private_job ? (tp_ctx->coh_listed || tp_ctx->coh_live_counted) : tp_hk_setup_unregister(tp_ctx,prepared)) spu_coh_unregister(tp_ctx);")
string(APPEND src [=[
int spu_run_spurs_job(spu_lifted_entry_fn entry,int image_id,uint32_t job_ea,uint32_t job_desc_size){
    return tp_run_prepared(-1,entry,image_id,job_ea,job_desc_size);
}
]=])
