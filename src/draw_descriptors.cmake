# Include late in resolution.cmake after the draw hooks. Keep the renderer's
# diagnostic format and first sampler match, including in reference mode.
tp_edit("#define LD_RECENT_DRAW_CAP 128u" "#define LD_RECENT_DRAW_CAP 128u\n#include \"${CMAKE_CURRENT_LIST_DIR}/draw_descriptors.h\"")
tp_edit("static ld_recent_draw g_ld_recent_draws[LD_RECENT_DRAW_CAP];" [=[
_Static_assert(SMP_RING_TABLES<=255 && SRV_TABLE_SIZE==16 && SMP_TABLE_SIZE==16 &&
               sizeof(u32)==4,"Review descriptor ring sizes");
static struct {
    int enabled,check;
    tp_desc_samplers samplers;
    tp_desc_snapshot history[LD_RECENT_DRAW_CAP];
    u64 checked;
} tp_dd;
static ld_recent_draw g_ld_recent_draws[LD_RECENT_DRAW_CAP];]=])
tp_edit("    tp_bind_begin(tp_draw_reference);" [=[
    tp_bind_begin(tp_draw_reference);
    memset(&tp_dd.samplers,0,sizeof(tp_dd.samplers));
    tp_dd.checked=0;
    tp_dd.enabled=!tp_draw_reference && !getenv("TP_LEGACY_DRAW_DESCRIPTORS");
    tp_dd.check=tp_dd.enabled && tp_draw_check;]=])
tp_edit("g.smp_ring_used = 0;" "g.smp_ring_used = 0; memset(&tp_dd.samplers,0,sizeof(tp_dd.samplers));")

# Keep the original allocation, descriptor copy and GPU handle arithmetic.
tp_edit([=[    for (u32 i = 0; i < g.smp_ring_used; i++) {
        if (memcmp(g.smp_ring_slots[i], slots, sizeof(g.smp_ring_slots[i])) == 0) {
            D3D12_GPU_DESCRIPTOR_HANDLE cached;]=] [=[    {
        u32 i=tp_dd.enabled ? tp_desc_sampler_find(&tp_dd.samplers,g.smp_ring_slots,g.smp_ring_used,slots) :
                              tp_desc_sampler_ref(g.smp_ring_slots,g.smp_ring_used,slots);
        if(tp_dd.check){
            u32 expected=tp_desc_sampler_ref(g.smp_ring_slots,g.smp_ring_used,slots);
            if(i!=expected){
                fprintf(stderr,"[tp-draw-fail] sampler ring index=%u expected=%u\n",i,expected);
                i=expected;
                tp_dd.enabled=0;
            }
        }
        if (i < g.smp_ring_used) {
            D3D12_GPU_DESCRIPTOR_HANDLE cached;]=])
set(tp_dd_eager [=[    u64 descriptor_signature =
        fnv1a(slots, sizeof(slots), 1469598103934665603ull);
    descriptor_signature =
        fnv1a(smp_slots, sizeof(smp_slots), descriptor_signature);
    if (vtex_mask)
        descriptor_signature =
            fnv1a(vtex_slots, sizeof(vtex_slots), descriptor_signature);]=])
string(REPLACE "u64 descriptor_signature =" "descriptor_signature =" tp_dd_checked "${tp_dd_eager}")
tp_edit("${tp_dd_eager}" "    u64 descriptor_signature=0;\n    if(!tp_dd.enabled || tp_dd.check){\n${tp_dd_checked}\n    }")
tp_edit("        draw->descriptor_signature = descriptor_signature;" [=[
        tp_desc_snapshot *snapshot=tp_dd.history+((serial-1u)&(LD_RECENT_DRAW_CAP-1u));
        snapshot->bytes=0;
        if(tp_dd.enabled){
            tp_desc_capture(snapshot,slots,smp_slots,vtex_mask?vtex_slots:NULL);
            if(tp_dd.check){
                if(tp_desc_signature(snapshot)!=descriptor_signature){
                    fprintf(stderr,"[tp-draw-fail] descriptor signature frame=%u\n",g_ld_frames);
                    snapshot->bytes=0;
                    tp_dd.enabled=0;
                }else{
                    ++tp_dd.checked;
                    if(!(tp_dd.checked&(tp_dd.checked-1)))
                        fprintf(stderr,"[tp-descriptors] verified=%llu\n",(unsigned long long)tp_dd.checked);
                }
            }
        }
        draw->descriptor_signature = descriptor_signature;]=])
tp_edit("        if (draw->serial != serial) continue;" [=[        if (draw->serial != serial) continue;
        const tp_desc_snapshot *snapshot=tp_dd.history+((serial-1u)&(LD_RECENT_DRAW_CAP-1u));]=])
tp_edit("                (unsigned long long)draw->descriptor_signature,"
        "                (unsigned long long)(snapshot->bytes?tp_desc_signature(snapshot):draw->descriptor_signature),")
