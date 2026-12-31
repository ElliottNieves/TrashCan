/* The stage selector first draws its whole set of cards in one scene.
 * Spread a bounded set of uploads over light frames before that transition.
 * Reuse space as each set is consumed. Difficulty opens with eight 16 MiB
 * cards at once, so only that group can use the full 128 MiB allowance.
 * Manifest labels are hints only. Lookup still requires the full content
 * key, original dimensions, mip count and normal prompt override checks. */
extern int tp_menu_upload_budget(void);
enum { TP_MAIN_END=10, TP_DIFFICULTY_END=18, TP_CARDS_END=24 };
static int tp_menu_slot(const char *label) {
    static const char *const cards[]={
        "menu/Tuika_tex","menu/Mission_00_babo1","menu/ma","menu/mi","menu/vs",
        "menu/st1","menu/st2","menu/st3","menu/st4","menu/st5",
        "menu/MainDish_babo","menu/Training_babo","menu/Hell_babo","menu/None_babo",
        "menu/SSP_Bonus00","menu/SSP_Bonus01","menu/SSP_Bonus02","menu/SSP_Bonus03",
        "hud/next","hud/hold","hud/tmp","hud/Outlamp","hud/info","hud/number"
    };
    _Static_assert(sizeof(cards)/sizeof(cards[0])==TP_CARDS_END,"menu staging layout");
    size_t len=strcspn(label,"\t\r\n");
    for(int i=0;i<TP_CARDS_END;i++){
        size_t n=strlen(cards[i]);
        if(len!=n && !(i>=2 && len==n+3 && label[n]=='_'))continue;
        if(i>=TP_DIFFICULTY_END && len==n+3 && !memcmp(label+n,"_vs",3))continue;
        if(!memcmp(label,cards[i],n))return i;
    }
    return -1;
}
static void tp_menu_register(tp_art_item *item,const char *label){
    const int slot=tp_menu_slot(label);
    /* ready.tsv puts the user's language first. Take at most one per card. */
    if(slot>=0 && !tp_art.cards[slot] && item->w==item->h &&
       (item->w==1024 || item->w==2048))tp_art.cards[slot]=item;
}
static void tp_menu_stage(void){
    if(!tp_art.staging)return;
    if(g_ld_frames>=1800 || (tp_art.outlamp && tp_art.outlamp->seen)){
        for(int i=0;i<TP_CARDS_END;i++){
            tp_art_item *item=tp_art.cards[i];
            if(item && item->staged){
                if(g.n_retired_textures>=MAX_RETIRED_TEXTURES)return;
                retire_texture(item->staged);
                item->staged=NULL;
                tp_art.staged_bytes-=item->w*item->h*4;
            }
        }
        tp_art.staging=0;
        return;
    }
    if(tp_art.next_card>=TP_CARDS_END || g_ld_frames<70 ||
       (g_ld_frames%4) || g.upload_used>(4u<<20))return;
    if(g_ld_frames>240 && tp_art.next_card<TP_MAIN_END)tp_art.next_card=TP_MAIN_END;
    if(tp_art.next_card==TP_MAIN_END && (g_ld_frames<260 || tp_art.staged_bytes>(20u<<20)))return;
    if(tp_art.next_card==TP_DIFFICULTY_END && tp_art.staged_bytes>(20u<<20))return;
    const u32 stop=tp_art.next_card<TP_MAIN_END?TP_MAIN_END:
                   tp_art.next_card<TP_DIFFICULTY_END?TP_DIFFICULTY_END:TP_CARDS_END;
    const u32 limit=stop==TP_DIFFICULTY_END?(128u<<20):(80u<<20);
    if(!tp_menu_upload_budget()){
        tp_art.next_card=stop;
        return;
    }
    while(tp_art.next_card<stop){
        tp_art_item *item=tp_art.cards[tp_art.next_card++];
        if(!item || item->seen || !item->base)continue;
        u32 bytes=item->w*item->h*4;
        if(bytes+tp_art.staged_bytes>limit ||
           (u64)g.upload_used+511+bytes+(64u<<20)>UPLOAD_SIZE)continue;
        const tex_level_t level={item->w,item->h,item->base,item->w*4,item->h};
        item->staged=create_texture_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,&level,1);
        if(!item->staged){tp_art.next_card=stop;return;}
        tp_art.staged_bytes+=bytes;
        if(tp_art.timing)fprintf(stderr,"[tp-menu-stage] frame=%u id=%.12s bytes=%u\n",
                                 g_ld_frames,item->id,bytes);
        break;
    }
}
