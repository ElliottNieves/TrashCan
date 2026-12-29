/* Included in the existing Windows MFC registry fixture. The synthetic
 * entry uses actual GETL command submission, private list stall and resume.
 * No game code, emulator launch or real audio/graphics device is involved. */
static uint8_t local_test_ls[2][SPU_LS_SIZE];
static uint8_t local_test_ref[2][SPU_LS_SIZE];
static const uint32_t local_test_r3[4]={0x00400006,0x14000,0x3435,0xabab};
static int local_test_mode,local_test_depth,local_test_skip;
static unsigned local_test_calls;
static mfc_engine *local_test_outer;

static void local_test_entry(spu_context *ctx){
    int inner_call=local_test_depth;
    ++local_test_calls;
    CHECK(ctx->ls==ctx->ls_store);
    CHECK(ctx->image_id==(inner_call ? 298404646 : 281619384));
    CHECK(ctx->gpr[3]._u32[2]==local_test_r3[2]);
    CHECK((ctx==tp_active_grid_ctx)==local_test_mode);
    mfc_engine *m=mfc_for(ctx);
    CHECK(m->queue_count==0 && m->tag_completed==UINT32_MAX);
    if(inner_call)CHECK(m!=local_test_outer);
    if(local_test_mode)CHECK(tp_active_grid_engine==m);
    const uint32_t ea=0x20000u+0x100u*inner_call;
    spu_ls_write32(ctx,0x1000,0x80000010u);
    spu_ls_write32(ctx,0x1004,ea);
    spu_ls_write32(ctx,0x1008,16);
    spu_ls_write32(ctx,0x100c,ea+16);
    ctx->mfc_lsa=0x2000;ctx->mfc_eal=0x1000;ctx->mfc_size=16;ctx->mfc_tag=3;
    spu_wrch(ctx,MFC_Cmd,spu_make_preferred_u32(MFC_GETL_CMD));
    CHECK(!memcmp(ctx->ls+0x2000,guest_memory+ea,16));
    CHECK(ctx->ls[0x2010]==0 && !(m->tag_completed&8u));
    CHECK(ctx->list_stall_mask==8u);
    if(!inner_call){
        local_test_outer=m;
        local_test_depth=1;
        int rc=local_test_mode
            ? tp_local_task_abi(local_test_entry,local_test_ls[1],0,298404646,1,local_test_r3,NULL)
            : spu_run_lifted_job_abi(local_test_entry,local_test_ls[1],0,298404646,1,local_test_r3,NULL);
        CHECK(rc==0);
        local_test_depth=0;
        CHECK(mfc_for(ctx)==m && !(m->tag_completed&8u));
        CHECK(ctx->list_stall_mask==8u && ctx->ls[0x2010]==0);
        if(local_test_mode)CHECK(tp_active_grid_engine==m && tp_active_grid_ctx==ctx);
        local_test_outer=NULL;
    }
    /* A deliberately abandoned stall must never carry into the next owner. */
    if(!local_test_skip){
        spu_wrch(ctx,MFC_WrListStallAck,spu_make_preferred_u32(3));
        CHECK((m->tag_completed&8u) && !ctx->list_stall_mask);
        CHECK(!memcmp(ctx->ls+0x2010,guest_memory+ea+16,16));
    }
}

static void exercise_local_mfc(void){
    CHECK(tp_local_mfc_eligible(1,281619384,0x685d00,145620,UINT64_C(0xc0c35264244b9928),0));
    CHECK(tp_local_mfc_eligible(2,298404646,0x6a9600,94108,UINT64_C(0xa6d1c34412a16aa3),0));
    CHECK(!tp_local_mfc_eligible(1,298404646,0x6a9600,94108,UINT64_C(0xa6d1c34412a16aa3),0));
    CHECK(!tp_local_mfc_eligible(2,281619384,0x685d00,145620,UINT64_C(0xc0c35264244b9928),0));
    CHECK(!tp_local_mfc_eligible(3,281619384,0x685d00,145620,UINT64_C(0xc0c35264244b9929),0));
    CHECK(!tp_local_mfc_eligible(3,281619384,0x685d00,145620,UINT64_C(0xc0c35264244b9928),8));
    CHECK(!tp_local_mfc_eligible(3,281619384,0x685d00,145621,UINT64_C(0xc0c35264244b9928),0));
    CHECK(!tp_local_mfc_eligible(3,281619384,0x685e00,145620,UINT64_C(0xc0c35264244b9928),0));
    CHECK(!tp_local_mfc_eligible(0,281619384,0x685d00,145620,UINT64_C(0xc0c35264244b9928),0));
    CHECK(!tp_local_mfc_eligible(3,380810790,0x685d00,145620,UINT64_C(0xc0c35264244b9928),0));
    for(unsigned iteration=0;iteration<12;iteration++){
        local_test_skip=(iteration%3)==0;
        for(unsigned i=0;i<0x120;i++)guest_memory[0x20000+i]=(uint8_t)(iteration+i+1);
        for(int direct=0; direct!=2; direct++){
            local_test_mode=direct;
            memset(local_test_ls,0,sizeof local_test_ls);
            size_t new_before=allocated,old_before=retired;
            uint64_t gen_before=atomic_load(&s_mfc_cache_generation);
            int rc=direct
                ? tp_local_task_abi(local_test_entry,local_test_ls[0],0,281619384,1,local_test_r3,NULL)
                : spu_run_lifted_job_abi(local_test_entry,local_test_ls[0],0,281619384,1,local_test_r3,NULL);
            CHECK(!rc && !tp_active_grid_ctx && !tp_active_grid_engine && !s_mfc_slots);
            CHECK(allocated-new_before==(direct?0u:2u));
            CHECK(retired-old_before==(direct?0u:2u));
            CHECK(atomic_load(&s_mfc_cache_generation)-gen_before==(direct?0u:2u));
            if(!direct)memcpy(local_test_ref,local_test_ls,sizeof local_test_ref);
            else CHECK(!memcmp(local_test_ref,local_test_ls,sizeof local_test_ref));
        }
    }
    CHECK(local_test_calls==48);
    memset(guest_memory,0,sizeof guest_memory);
    if(g_fail)abort();
}
