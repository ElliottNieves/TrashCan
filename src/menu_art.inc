/* The stage selector first draws its whole set of cards in one scene.
 * Spread a bounded set of uploads over light frames before that transition.
 * Reuse space as each set is consumed. On devices with room to spare,
 * stage all nine small main menu cards and stream the single large atlas
 * in strips through the spare manual slot. Never upload 64 MiB here.
 * Manifest labels are hints only. Lookup still requires the full content
 * key, original dimensions, mip count and normal prompt override checks. */
extern int tp_menu_upload_budget(void);
#include "menu_residency.h"
enum { TP_MAIN_ATLAS=2, TP_MAIN_END=10, TP_DIFFICULTY_END=18, TP_HUD_END=24, TP_CARDS_END=27 };
_Static_assert(sizeof(tp_art.cards)/sizeof(tp_art.cards[0])==TP_CARDS_END,"art slot count");
static int tp_menu_slot(const char *label) {
    static const char *const cards[]={
        "menu/Tuika_tex","menu/Mission_00_babo1","menu/ma","menu/mi","menu/vs",
        "menu/st1","menu/st2","menu/st3","menu/st4","menu/st5",
        "menu/MainDish_babo","menu/Training_babo","menu/Hell_babo","menu/None_babo",
        "menu/SSP_Bonus00","menu/SSP_Bonus01","menu/SSP_Bonus02","menu/SSP_Bonus03",
        "hud/next","hud/hold","hud/tmp","hud/Outlamp","hud/info","hud/number",
        "title/TMsan","title/PRESS_START","menu/Kanban_tex_01"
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
    if(slot<0 || tp_art.cards[slot])return;
    if((item->w==item->h && (item->w==1024 || item->w==2048)) ||
       (slot==TP_MAIN_ATLAS && item->w==4096 && item->h==4096) ||
       (slot==TP_HUD_END+1 && item->w==4096 && item->h==1024))tp_art.cards[slot]=item;
}
static inline tp_art_item *tp_menu_large_card(void){
    tp_art_item *item=tp_art.cards[TP_MAIN_ATLAS];
    if(tp_art.staging && item && item->w==4096 && item->h==4096 &&
       !item->seen && item->base)return item;
    return NULL;
}
static void tp_menu_queue(u32 *next,u32 first,u32 stop,u32 limit);
static int tp_menu_retire_from(int first){
    for(int i=first;i<TP_CARDS_END;i++){
        tp_art_item *item=tp_art.cards[i];
        if(!item || !item->staged)continue;
        if(g.n_retired_textures>=MAX_RETIRED_TEXTURES)return 0;
        retire_texture(item->staged);
        item->staged=NULL;
        tp_art.staged_bytes-=item->w*item->h*4;
    }
    return 1;
}
static void tp_menu_stage(void){
    if(!tp_art.staging)return;
    if(tp_art.outlamp && tp_art.outlamp->seen){
        if(tp_menu_retire_from(0))tp_art.staging=0;
        return;
    }
    if(!tp_menu_can_keep(g_ld_frames)){
        if(tp_menu_retire_from(0)){
            tp_art.next_title=0;
            tp_art.next_card=TP_MAIN_END;
        }
        return;
    }
    if(g_ld_frames<70){
        // The first real scene can arrive before the timed cards when
        // splash skipping is active. Use empty lists for one title image
        // each. Do not advance the ordinary menu cursor or take HUD space.
        if(g_ld_frames>=2 && !(g_ld_frames%3) && g.upload_used<=(1u<<20) &&
           tp_art.next_title<TP_CARDS_END-TP_HUD_END)
            tp_menu_queue(&tp_art.next_title,TP_HUD_END,TP_CARDS_END,36u<<20);
        return;
    }
    if(tp_art.next_title){
        if(!tp_menu_retire_from(TP_HUD_END))return;
        tp_art.next_title=0;
    }
    if(tp_art.next_card>=TP_HUD_END || (g_ld_frames%4) || g.upload_used>(4u<<20))return;
    if(g_ld_frames>240 && tp_art.next_card<TP_MAIN_END)tp_art.next_card=TP_MAIN_END;
    if(tp_art.next_card==TP_MAIN_END && (g_ld_frames<260 || tp_art.staged_bytes>(20u<<20)))return;
    if(tp_art.next_card==TP_DIFFICULTY_END && tp_art.staged_bytes>(20u<<20))return;
    const u32 stop=tp_art.next_card<TP_MAIN_END?TP_MAIN_END:
                   tp_art.next_card<TP_DIFFICULTY_END?TP_DIFFICULTY_END:TP_HUD_END;
    const u32 limit=stop==TP_DIFFICULTY_END?(128u<<20):(80u<<20);
    tp_menu_queue(&tp_art.next_card,0,stop,limit);
}
static void tp_menu_queue(u32 *next,u32 first,u32 stop,u32 limit){
    if(!tp_menu_upload_budget()){
        *next=stop-first;
        return;
    }
    while(first+*next<stop){
        tp_art_item *item=tp_art.cards[first+(*next)++];
        if(!item || item->seen || !item->base || item->staged)continue;
        if(item->w==4096 && item->h==4096)continue;
        u32 bytes=item->w*item->h*4;
        if(stop==TP_MAIN_END && bytes+tp_art.staged_bytes>limit && tp_menu_spare(1536))
            limit=144u<<20;
        if(bytes+tp_art.staged_bytes>limit ||
           (u64)g.upload_used+511+bytes+(64u<<20)>UPLOAD_SIZE)continue;
        const tex_level_t level={item->w,item->h,item->base,item->w*4,item->h};
        item->staged=create_texture_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,&level,1);
        if(!item->staged){*next=stop-first;return;}
        tp_art.staged_bytes+=bytes;
        if(tp_art.timing)fprintf(stderr,"[tp-menu-stage] frame=%u id=%.12s bytes=%u\n",
                                 g_ld_frames,item->id,bytes);
        break;
    }
}
