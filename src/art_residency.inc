/* Renderer thread only. The manifest labels are eviction hints for already
 * validated replacements. Do not infer a screen from guest addresses, which
 * the game recycles. Keep gameplay, prompts and the manual background on
 * the ordinary cache policy. */
enum { TP_ART_SPLASH=1, TP_ART_MANUAL=2 };
static u32 tp_art_residency_kind(const tp_art_item *item,u32 mips){
    if(mips!=1 || item->w!=4096 || item->h!=4096)return 0;
    for(u32 i=0;i<tp_manual.count;i++)
        if(!memcmp(item->id,tp_manual.pages[i].id,65))return TP_ART_MANUAL;
    for(u32 i=0;i<tp_art.splash_count;i++)
        if(!memcmp(item->id,tp_art.splash[i],65))return TP_ART_SPLASH;
    return 0;
}

/* Only on a descriptor miss. last_hash_frame tracks the last bind when
 * texture refresh is enabled. Prefer a splash after a full fade, then
 * reuse the oldest manual page beyond the three most recently drawn.
 * Leave room for both a staging upload and the retiring texture. */
static u32 tp_art_cold_slot(const texcache_t *slots,u32 count,u32 frame,
                            int refresh_enabled,u32 retired){
    if(!refresh_enabled || retired>MAX_RETIRED_TEXTURES-2 ||
       (!tp_art.splash_count && !tp_manual.count))return MAX_TEXTURES;
    u32 splash=MAX_TEXTURES,page=MAX_TEXTURES,pages=0;
    for(u32 i=0;i<count;i++){
        const texcache_t *e=slots+i;
        if(!e->tp_art_kind || !e->tp_art_rgba || !e->tex || e->tp_prompt || e->tp_region)continue;
        if(e->tp_art_kind==TP_ART_SPLASH && frame-e->last_hash_frame>=30u){
            if(splash==MAX_TEXTURES || e->last_use_serial<slots[splash].last_use_serial)splash=i;
        }else if(e->tp_art_kind==TP_ART_MANUAL){
            ++pages;
            if(page==MAX_TEXTURES || e->last_use_serial<slots[page].last_use_serial)page=i;
        }
    }
    if(splash!=MAX_TEXTURES)return splash;
    if(pages>3 && frame-slots[page].last_hash_frame>=2u)return page;
    return MAX_TEXTURES;
}
