// Render-thread only. Reuse two pure steps of get_pso, including the incoming
// key as an input to each. Guest memory can change at the same address.
// Always collect the live fragment constants, even on a matching program.
static struct {
    u64 fp_seed, fp_key, state_seed, state_key;
    u32 fp_length;
    u8 program[4096];
    render_state_t state;
    int have_state, check, disabled;
    u64 calls, fragments, states, slot_hits, hint_hits;
    u32 hints[512];
} tp_keys;

static void tp_keys_begin(void) {
    memset(&tp_keys,0,sizeof(tp_keys));
    tp_keys.check=tp_draw_check || getenv("TP_CHECK_DRAW_KEYS")!=NULL;
    tp_keys.disabled=getenv("TP_LEGACY_DRAW_KEYS")!=NULL;
}

static u64 tp_fragment_key(const u8 *program,u32 length,u64 seed) {
    if(tp_draw_reference || tp_keys.disabled || !length || length>sizeof(tp_keys.program))
        return rsx_fp_structural_hash(program,length,seed);
    if(tp_keys.fp_length==length && tp_keys.fp_seed==seed &&
       !memcmp(tp_keys.program,program,length)){
        if(tp_keys.check){
            ++tp_keys.fragments;
            const u64 ref=rsx_fp_structural_hash(program,length,seed);
            if(ref!=tp_keys.fp_key){
                fprintf(stderr,"[tp-draw-fail] fragment key frame=%u\n",g_ld_frames);
                tp_keys.disabled=1;
                return ref;
            }
        }
        return tp_keys.fp_key;
    }
    // Hash the snapshot itself so a later write cannot poison the entry.
    memcpy(tp_keys.program,program,length);
    tp_keys.fp_seed=seed;
    tp_keys.fp_length=length;
    tp_keys.fp_key=rsx_fp_structural_hash(tp_keys.program,length,seed);
    return tp_keys.fp_key;
}

static u64 tp_state_key(const render_state_t *state,u64 seed) {
    if(tp_draw_reference || tp_keys.disabled)
        return ld_hash_structural_render_state(state,seed);
    if(tp_keys.have_state && tp_keys.state_seed==seed &&
       !memcmp(&tp_keys.state,state,sizeof(*state))){
        if(tp_keys.check){
            ++tp_keys.states;
            const u64 ref=ld_hash_structural_render_state(state,seed);
            if(ref!=tp_keys.state_key){
                fprintf(stderr,"[tp-draw-fail] render state key frame=%u\n",g_ld_frames);
                tp_keys.disabled=1;
                return ref;
            }
        }
        return tp_keys.state_key;
    }
    memcpy(&tp_keys.state,state,sizeof(*state));
    tp_keys.have_state=1;
    tp_keys.state_seed=seed;
    tp_keys.state_key=ld_hash_structural_render_state(&tp_keys.state,seed);
    return tp_keys.state_key;
}
