# Transform the original, locally maintained decoder for both the live
# renderer and the standalone test. No guest, upstream or build-tree edits.
file(READ "${CMAKE_CURRENT_LIST_DIR}/vertex_index16.inc" tp_index_source)
function(tp_index_patch before after)
    string(FIND "${tp_index_source}" "${before}" at)
    if(at LESS 0)
        message(FATAL_ERROR "Review vertex index decoder for ${before}")
    endif()
    string(REPLACE "${before}" "${after}" tp_index_source "${tp_index_source}")
    set(tp_index_source "${tp_index_source}" PARENT_SCOPE)
endfunction()

tp_index_patch([=[    rsx_vertex_ref *refs=dc.refs;
    for(u32 b=0;b<dc.n_idx;b++){]=] [=[    rsx_vertex_ref *refs=dc.refs;
    u32 save_slot=UINT32_MAX;
    const u8 *snapshot=NULL;
    int hit=0;
    if(tp_i16cache.enabled && count>=TP_INDEX_MIN && count<=TP_INDEX_MAX){
        /* Use the same byte snapshot for proof, decoding and storage.
         * A changing guest buffer cannot poison a future hit. In check
         * mode the reference path already owns a suitable snapshot. */
        if(!raw){
            size_t offset=0;
            for(u32 b=0;b<dc.n_idx;b++){
                size_t size=(size_t)dc.idx[b].count*2;
                memcpy(tp_i16cache.scratch+offset,sources[b],size);
                sources[b]=tp_i16cache.scratch+offset;
                offset+=size;
            }
        }
        snapshot=raw?raw:tp_i16cache.scratch;
        hit=tp_index_lookup(snapshot,count,sentinel,base,refs,map,&unique,&save_slot);
        if(hit)occurrences=count;
    }
    if(!hit)for(u32 b=0;b<dc.n_idx;b++){]=])
tp_index_patch("    dc.n_source_refs=occurrences;" [=[    if(save_slot!=UINT32_MAX && occurrences==count && !dc.n_cuts)
        tp_index_save(save_slot,snapshot,count,sentinel,refs,map,unique);
    dc.n_source_refs=occurrences;]=])
tp_index_patch("        tp_index16.checked+=count;" [=[        if(hit)tp_i16cache.verified+=count;
        tp_index16.checked+=count;]=])

if(CMAKE_SCRIPT_MODE_FILE)
    # The standalone harness includes the unmodified implementation first.
    # Emit the candidate function alone alongside that reference.
    string(FIND "${tp_index_source}" "static int tp_index16_run(" tp_index_start)
    if(tp_index_start LESS 0)
        message(FATAL_ERROR "Review tp_index16_run signature")
    endif()
    string(SUBSTRING "${tp_index_source}" ${tp_index_start} -1 tp_index_function)
    file(WRITE "${CMAKE_CURRENT_LIST_DIR}/../.local/index_reuse.generated.inc" "${tp_index_function}")
else()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/vertex_index16.inc")
    tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/vertex_index16.inc\""
            "#include \"${CMAKE_CURRENT_LIST_DIR}/index_reuse.h\"\n${tp_index_source}")
    tp_edit("    memset(&tp_index16,0,sizeof(tp_index16));" [=[    memset(&tp_index16,0,sizeof(tp_index16));
    { const char *s=getenv("TP_INDEX_REUSE");tp_index_reset(s && !strcmp(s,"1")); }]=])
    tp_edit("    if(tp_index16.enabled && (tp_pose_log || tp_remap.check || tp_gpu.enabled) && g_ld_frames%120==0)" [=[    if(tp_index16.enabled && tp_i16cache.enabled && (tp_pose_log || tp_remap.check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-index-reuse] frame=%u hits=%llu misses=%llu restored=%llu verified=%llu\n",
                g_ld_frames,tp_i16cache.hits,tp_i16cache.misses,tp_i16cache.restored,tp_i16cache.verified);
    if(tp_index16.enabled && (tp_pose_log || tp_remap.check || tp_gpu.enabled) && g_ld_frames%120==0)]=])
endif()
