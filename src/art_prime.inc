// One reader owns the manifest, budget and registration. Each work item
// has a separate validated file handle and decompressor. All workers are
// joined before any image can be used or the codec can be unloaded.
enum { TP_PRIME_BATCH=48 };
typedef struct {
    HANDLE file;
    DWORD stored,bytes;
    tp_art_header head;
    u32 bucket;
    char id[65],label[448];
    u8 *pixels;
} tp_prime_input;
typedef struct {
    PTP_WORK work;
    unsigned helpers,count,loaded;
    volatile LONG cursor;
    u64 bytes;
    unsigned order[TP_PRIME_BATCH];
    tp_prime_input entries[TP_PRIME_BATCH];
} tp_prime_queue;

static void tp_prime_process(tp_prime_queue *q){
    for(;;){
        unsigned i=(unsigned)InterlockedIncrement(&q->cursor)-1;
        if(i>=q->count)return;
        tp_prime_input *job=&q->entries[q->order[i]];
        u8 *data=(u8*)malloc(job->bytes);
        if(data && !tp_art_read_pixels(job->file,job->stored,data,job->bytes)){
            free(data);
            data=NULL;
        }
        CloseHandle(job->file);
        job->pixels=data;
    }
}
static void CALLBACK tp_prime_worker(PTP_CALLBACK_INSTANCE instance,void *context,PTP_WORK work){
    tp_prime_process((tp_prime_queue*)context);
}
static void tp_prime_start(tp_prime_queue *q){
    DWORD_PTR mask=0,system=0;
    if(getenv("TP_ART_SERIAL") ||
       !GetProcessAffinityMask(GetCurrentProcess(),&mask,&system))return;
    unsigned cpus=0;
    for(;mask;mask&=mask-1)++cpus;
    if(cpus<4)return;
    q->work=CreateThreadpoolWork(tp_prime_worker,q,NULL);
    if(q->work)q->helpers=cpus>=8?3:cpus>=6?2:1;
}

static void tp_prime_flush(tp_prime_queue *q){
    if(!q->count)return;
    // Start large compressed reads first so smaller images can finish
    // alongside them. Only reorder work indices. The byte budget, labels
    // and registration priority still follow the original manifest.
    for(unsigned i=0;i<q->count;++i){
        unsigned j=i;
        while(j && q->entries[q->order[j-1]].stored<q->entries[i].stored){
            q->order[j]=q->order[j-1];
            --j;
        }
        q->order[j]=i;
    }
    q->cursor=0;
    const unsigned workers=q->helpers<q->count?q->helpers:q->count-1;
    for(unsigned i=0;i<workers;i++)SubmitThreadpoolWork(q->work);
    tp_prime_process(q);
    if(workers)WaitForThreadpoolWorkCallbacks(q->work,TRUE);
    // Registration order controls the preferred variant when multiple
    // images share a label. It must not depend on worker completion order.
    for(unsigned i=0;i<q->count;i++){
        tp_prime_input *job=&q->entries[i];
        tp_art_item *item=tp_art_find(job->id,job->bucket);
        if(!job->pixels || !item || item->id[0]){
            free(job->pixels);
            q->bytes-=job->bytes;
            continue;
        }
        memcpy(item->id,job->id,65);
        item->base=job->pixels;
        item->w=job->head.w;
        item->h=job->head.h;
        q->loaded++;
        const char *label=job->label;
        if(tp_art.staging)tp_menu_register(item,label);
        if(!strncmp(label,"hud/Outlamp\t",12))tp_art.outlamp=item;
        if(tp_art.page_stage && item->w==4096 && item->h==4096){
            const size_t len=strcspn(label,"\t\r\n");
            if(!tp_art.gameover && (len==16 || (len==19 && label[16]=='_')) &&
               !memcmp(label,"results/GAMEOVER",16))tp_art.gameover=item;
            if(len==20 && !memcmp(label,"splash/KIDOU_LOGO_00",20))
                tp_art.boot_first[0]=item;
            if(len==13 && !memcmp(label,"splash/kiyaku",13))
                tp_art.boot_first[1]=item;
            if(len==17 && !memcmp(label,"menu/SLIDE_HAIKEI",17))
                tp_art.manual_first[0]=item;
            if(!strncmp(label,"manual/Manual_",14))
                tp_art.manual_first[1]=item;
        }
    }
    q->count=0;
}

/* Only the launcher's generated pack has a complete index of stock DDS
 * sources. A loose pack may override anything, even without a manifest.
 * This rejects impossible candidates only. A hit still needs the full key. */
static u32 tp_catalog_sizes[13];
static int tp_catalog_record(const char *label){
    const char *dims=strchr(label,'\t');
    unsigned w,h;
    char end;
    if(!dims || sscanf(dims+1,"%4ux%4u%c",&w,&h,&end)!=3 || end!='\t' ||
       !w || !h || w>4096 || h>4096)return 0;
    if(!(w&(w-1)) && !(h&(h-1)))tp_catalog_sizes[__builtin_ctz(w)]|=h;
    return 1;
}
static int tp_catalog_possible(u32 w,u32 h,u32 format,u32 remap){
    if(!tp_art.catalog)return 1;
    if(remap!=0xaae4 || (format!=0x86 && format!=0x87 && format!=0x88))return 0;
    if(!w || !h || w>4096 || h>4096 || (w&(w-1)) || (h&(h-1)))return 1;
    return (tp_catalog_sizes[__builtin_ctz(w)] & h)!=0;
}

/* Load display assets before the first visible frame. Limit the amount
 * retained on small systems. Missing assets, partial overrides and loose
 * packs without a manifest still use the ordinary on-demand path.
 * The same guest-byte key and scale checks apply at draw time. */
static void tp_art_prime(void){
    tp_art.catalog=0;
    memset(tp_catalog_sizes,0,sizeof(tp_catalog_sizes));
    int indexed=getenv("TP_ART_CATALOG")!=NULL;
    MEMORYSTATUSEX memory={.dwLength=sizeof(MEMORYSTATUSEX)};
    /* Even without room to preload, keep the small list of residency hints. */
    const u64 limit=!GlobalMemoryStatusEx(&memory) || memory.ullAvailPhys<((u64)2<<30) ? 0:
        memory.ullAvailPhys>=((u64)24<<30) ? ((u64)2048<<20):
        memory.ullAvailPhys>=((u64)10<<30) ? ((u64)1152<<20):
        memory.ullAvailPhys>=((u64)5<<30) ? ((u64)576<<20) : ((u64)192<<20);
    wchar_t path[MAX_PATH];
    size_t n=wcslen(tp_art.pack);
    memcpy(path,tp_art.pack,n*sizeof(wchar_t));
    memcpy(path+n,L"\\ready.tsv",sizeof(L"\\ready.tsv"));
    FILE *list=_wfopen(path,L"rb");
    if(!list)return;
    char line[512];
    tp_prime_queue queue={0};
    if(limit)tp_prime_start(&queue);
    ULONGLONG when=GetTickCount64();
    const char *skip=getenv("TP_SKIP_SPLASH");
    const int quick=skip && !strcmp(skip,"1");
    /* The launcher orders ready.tsv by the selected language and by
     * groups that appear together. Scan to the end for manual page IDs
     * even when the preload budget is full. Only validated file headers
     * govern allocation. Never turn a label into a filesystem path. */
    unsigned lines=0,first_manual=0;
    while(++lines<=TP_ART_RECORDS && fgets(line,sizeof(line),list)){
        if(strspn(line,"0123456789abcdef")!=64 || line[64]!='\t'){indexed=0;continue;}
        line[64]=0;
        const char *label=line+65;
        if(indexed && !tp_catalog_record(label))indexed=0;
        if(!strncmp(label,"splash/",7) && tp_art.splash_count<64)
            memcpy(tp_art.splash[tp_art.splash_count++],line,65);
        if(!strncmp(label,"manual/",7)){
            tp_manual_register(line,label);
            if(first_manual || strcspn(label,"\t\r\n")!=19 || strncmp(label+16,"_00",3))continue;
            first_manual=1;
        }
        if(queue.loaded+queue.count>=512 || queue.bytes>=limit)tp_prime_flush(&queue);
        if(queue.loaded>=512 || queue.bytes>=limit)continue;
        /* The first logo is bound during boot before the timed-card skip. */
        if(quick && strncmp(label,"splash/KIDOU_LOGO_00",20) &&
           (!strncmp(label,"splash/KIDOU_LOGO_",18) ||
                     !strncmp(label,"splash/KIDOU_TENKAN_",20)))continue;
        if(!strncmp(label,"menu/StaffRoll_",15) || !strncmp(label,"ending/",7))continue;
        unsigned a,b;
        if(sscanf(line,"%2x%2x",&a,&b)!=2)continue;
        tp_art_item *item=tp_art_find(line,a+256*b);
        if(!item || item->id[0])continue;
        tp_art_path(path,tp_art.pack,line);
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                                FILE_FLAG_SEQUENTIAL_SCAN,NULL);
        if(file==INVALID_HANDLE_VALUE)continue;
        DWORD stored=0;
        tp_art_header head;
        if(tp_art_read_header(file,&head,&stored) && head.h<=4096){
            const DWORD bytes=head.w*head.h*4;
            if(queue.bytes+bytes>limit)tp_prime_flush(&queue);
            if(queue.bytes+bytes<=limit){
                tp_prime_input *job=&queue.entries[queue.count++];
                job->file=file;
                job->stored=stored;
                job->bytes=bytes;
                job->bucket=a+256*b;
                job->head=head;
                memcpy(job->id,line,65);
                memcpy(job->label,label,strlen(label)+1);
                queue.bytes+=bytes;
                if(!queue.work || queue.count==TP_PRIME_BATCH)tp_prime_flush(&queue);
                continue;
            }
        }
        CloseHandle(file);
    }
    tp_art.catalog=indexed && lines>1 && feof(list) && !ferror(list);
    fclose(list);
    tp_prime_flush(&queue);
    if(queue.work)CloseThreadpoolWork(queue.work);
    fprintf(stderr,"[tp-art-prime] loaded=%u bytes=%llu ms=%llu helpers=%u\n",queue.loaded,
            (unsigned long long)queue.bytes,(unsigned long long)(GetTickCount64()-when),queue.helpers);
}
