/* Load display assets before the first visible frame. Limit the amount
 * retained on small systems. Missing assets, partial overrides and loose
 * packs without a manifest still use the ordinary on-demand path.
 * The same guest-byte key and scale checks apply at draw time. */
static void tp_art_prime(void){
    MEMORYSTATUSEX memory={.dwLength=sizeof(MEMORYSTATUSEX)};
    if(!GlobalMemoryStatusEx(&memory) || memory.ullAvailPhys<((u64)2<<30))return;
    const u64 limit=memory.ullAvailPhys>=((u64)24<<30) ? ((u64)2048<<20):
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
    // HUD first, then boot, then menu if there's room. Offline pack keys
    // are fixed hexadecimal, never accept a path supplied in a label.
    // A new stage can also load large results cards. Keep the old priority
    // order and use remaining room for these, then optional menu pages.
    for(int phase=0;phase<6;phase++){
        rewind(list);
        unsigned lines=0;
        while(loaded<512 && ++lines<=TP_ART_RECORDS && fgets(line,sizeof(line),list)){
            if(strspn(line,"0123456789abcdef")!=64 || line[64]!='\t')continue;
            const char *label=line+65;
            if(quick && (!strncmp(label,"splash/KIDOU_LOGO_",18) ||
                         !strncmp(label,"splash/KIDOU_TENKAN_",20)))continue;
            // Leave staff rolls and ending stills on demand. Keep the
            // pre-load budget available to frequently drawn HUD elements.
            if(!strncmp(label,"menu/StaffRoll_",15))continue;
            int kind=!strncmp(label,"hud/",4)?0:
                     !strncmp(label,"splash/",7)||!strncmp(label,"title/",6)?1:
                     !strncmp(label,"menu/",5)?2:
                     !strncmp(label,"results/CLEARCLEAN_us\t",22)?3:
                     !strncmp(label,"results/",8)?4:
                     !strncmp(label,"manual/",7)||!strncmp(label,"ranking/",8)?5:-1;
            if(kind!=phase)continue;
            line[64]=0;
            unsigned a,b;
            if(sscanf(line,"%2x%2x",&a,&b)!=2)continue;
            tp_art_item *item=tp_art_find(line,a+256*b);
            if(!item || item->id[0])continue;
            tp_art_path(path,tp_art.pack,line);
            HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                                    FILE_FLAG_SEQUENTIAL_SCAN,NULL);
            if(file==INVALID_HANDLE_VALUE)continue;
            DWORD got=0;
            LARGE_INTEGER size;
            tp_art_header head;
            if(ReadFile(file,&head,sizeof(head),&got,NULL) && got==sizeof(head) &&
               !memcmp(head.magic,"TPRGBA1",8) && head.w && head.w<=4096 && head.h && head.h<=4096 &&
               GetFileSizeEx(file,&size) && size.QuadPart==16+(u64)head.w*head.h*4){
                const DWORD bytes=head.w*head.h*4;
                if(used+bytes<=limit){
                    u8 *p=(u8*)malloc(bytes);
                    if(p && ReadFile(file,p,bytes,&got,NULL) && got==bytes){
                        memcpy(item->id,line,65);
                        item->base=p;
                        item->w=head.w;
                        item->h=head.h;
                        used+=bytes;
                        loaded++;
                    }else free(p);
                }
            }
            CloseHandle(file);
        }
    }
    fclose(list);
    fprintf(stderr,"[tp-art-prime] loaded=%u bytes=%llu ms=%llu\n",loaded,
            (unsigned long long)used,(unsigned long long)(GetTickCount64()-when));
}
