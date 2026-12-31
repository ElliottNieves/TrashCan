/* One forward read for the in-game manual. After the upload ring owns
 * a copy, reuse the warm page allocation for its successor. A page turn
 * never needs a second 64 MiB warm slot. Only the renderer touches the
 * texture cache. The worker owns pixels until its callback returns. */
typedef struct {char id[65],locale[2];unsigned number;} tp_manual_page;
static struct {
    tp_manual_page pages[128];
    unsigned count;
    const tp_manual_page *pending,*desired;
    PTP_WORK work;
    wchar_t path[MAX_PATH];
    u8 *pixels;
    volatile LONG status; /* 0 reading, 1 complete, -1 failed */
} tp_manual;

static void tp_manual_register(const char *id,const char *label) {
    /* Keys have already passed the manifest's 64 hex digit check. Page
     * names are only hints, never paths or substitutes for an exact key. */
    if(tp_manual.count>=128 || _strnicmp(label,"manual/Manual_",14) ||
       strcspn(label,"\t\r\n")!=19 || label[16]!='_' ||
       label[17]<'0' || label[17]>'9' || label[18]<'0' || label[18]>'9')return;
    tp_manual_page *p=&tp_manual.pages[tp_manual.count++];
    memcpy(p->id,id,65);
    memcpy(p->locale,label+14,2);
    p->number=(label[17]-'0')*10+label[18]-'0';
}

static void CALLBACK tp_manual_read(PTP_CALLBACK_INSTANCE instance,void *context,PTP_WORK work) {
    (void)instance;(void)context;(void)work;
    const int ok=tp_art_load_exact(tp_manual.path,tp_manual.pixels,4096,4096);
    InterlockedExchange(&tp_manual.status,ok?1:-1);
}

static void tp_manual_submit(void){
    tp_manual.pending=tp_manual.desired;
    tp_art_path(tp_manual.path,tp_art.pack,tp_manual.pending->id);
    InterlockedExchange(&tp_manual.status,0);
    SubmitThreadpoolWork(tp_manual.work);
}

/* Rapid turns can make the current read obsolete. Keep only the newest
 * requested successor and recycle the worker's buffer once it is idle. */
static void tp_manual_pump(void){
    if(!tp_manual.pending || tp_manual.pending==tp_manual.desired ||
       !InterlockedCompareExchange(&tp_manual.status,0,0))return;
    WaitForThreadpoolWorkCallbacks(tp_manual.work,FALSE);
    if(tp_manual.desired)tp_manual_submit();
    else{
        free(tp_manual.pixels);
        tp_manual.pixels=NULL;
        tp_manual.pending=NULL;
    }
}

/* Return true only if the worker took ownership. The allocation may be
 * the warm page, a cached page, or a first on-demand decode. */
static int tp_manual_after_upload(tp_art_item *item,u8 *data) {
    if(!data || item->w!=4096 || item->h!=4096)return 0;
    for(unsigned i=0;i<tp_manual.count;i++){
        const tp_manual_page *p=tp_manual.pages+i;
        if(memcmp(item->id,p->id,65))continue;
        tp_manual.desired=NULL;
        for(unsigned j=0;j<tp_manual.count;j++){
            const tp_manual_page *next=tp_manual.pages+j;
            if(next->number!=p->number+1 || memcmp(next->locale,p->locale,2))continue;
            tp_manual.desired=next;
            if(tp_manual.pending){
                tp_manual_pump();
                return 0;
            }
            if(!tp_manual.work)tp_manual.work=CreateThreadpoolWork(tp_manual_read,NULL,NULL);
            if(!tp_manual.work)return 0;
            tp_manual.pixels=data;
            if(data==item->base)item->base=NULL;
            if(data==item->pixels){
                item->pixels=NULL;
                tp_art.cached-=4096u*4096u*4u;
            }
            tp_manual_submit();
            return 1;
        }
        tp_manual_pump();
        return 0;
    }
    return 0;
}

static void tp_manual_take(tp_art_item *item) {
    if(!tp_manual.pending || memcmp(item->id,tp_manual.pending->id,65))return;
    WaitForThreadpoolWorkCallbacks(tp_manual.work,FALSE);
    if(tp_manual.status>0 && !item->base && !item->pixels){
        item->base=tp_manual.pixels;
        item->w=item->h=4096;
        if(tp_art.timing)fprintf(stderr,"[tp-manual] ready page=%u\n",tp_manual.pending->number);
    }else free(tp_manual.pixels);
    tp_manual.pixels=NULL;
    tp_manual.pending=tp_manual.desired=NULL;
}

static void tp_manual_close(void) {
    if(tp_manual.work){
        WaitForThreadpoolWorkCallbacks(tp_manual.work,TRUE);
        CloseThreadpoolWork(tp_manual.work);
    }
    free(tp_manual.pixels);
    memset(&tp_manual,0,sizeof(tp_manual));
}
