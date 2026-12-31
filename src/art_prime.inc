/* Load display assets before the first visible frame. Limit the amount
 * retained on small systems. Missing assets, partial overrides and loose
 * packs without a manifest still use the ordinary on-demand path.
 * The same guest-byte key and scale checks apply at draw time. */
static void tp_art_prime(void){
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
    u64 used=0;
    u32 loaded=0;
    ULONGLONG when=GetTickCount64();
    const char *skip=getenv("TP_SKIP_SPLASH");
    const int quick=skip && !strcmp(skip,"1");
    /* The launcher orders ready.tsv by the selected language and by
     * groups that appear together. Scan to the end for manual page IDs
     * even when the preload budget is full. Only validated file headers
     * govern allocation. Never turn a label into a filesystem path. */
    unsigned lines=0,first_manual=0;
    while(++lines<=TP_ART_RECORDS && fgets(line,sizeof(line),list)){
        if(strspn(line,"0123456789abcdef")!=64 || line[64]!='\t')continue;
        line[64]=0;
        const char *label=line+65;
        if(!strncmp(label,"splash/",7) && tp_art.splash_count<64)
            memcpy(tp_art.splash[tp_art.splash_count++],line,65);
        if(!strncmp(label,"manual/",7)){
            tp_manual_register(line,label);
            if(first_manual || strcspn(label,"\t\r\n")!=19 || strncmp(label+16,"_00",3))continue;
            first_manual=1;
        }
        if(loaded>=512 || used>=limit)continue;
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
            if(used+bytes<=limit){
                u8 *p=(u8*)malloc(bytes);
                if(p && tp_art_read_pixels(file,stored,p,bytes)){
                    memcpy(item->id,line,65);
                    item->base=p;
                    item->w=head.w;
                    item->h=head.h;
                    if(tp_art.staging)tp_menu_register(item,label);
                    if(tp_art.page_stage && head.w==4096 && head.h==4096){
                        const size_t len=strcspn(label,"\t\r\n");
                        if(len==20 && !memcmp(label,"splash/KIDOU_LOGO_00",20))
                            tp_art.boot_first[0]=item;
                        if(len==13 && !memcmp(label,"splash/kiyaku",13))
                            tp_art.boot_first[1]=item;
                        if(!strncmp(label,"menu/SLIDE_HAIKEI",17) && strcspn(label,"\t\r\n")==17)
                            tp_art.manual_first[0]=item;
                        if(!strncmp(label,"manual/Manual_",14))
                            tp_art.manual_first[1]=item;
                    }
                    used+=bytes;
                    loaded++;
                }else free(p);
            }
        }
        CloseHandle(file);
    }
    fclose(list);
    fprintf(stderr,"[tp-art-prime] loaded=%u bytes=%llu ms=%llu\n",loaded,
            (unsigned long long)used,(unsigned long long)(GetTickCount64()-when));
}
