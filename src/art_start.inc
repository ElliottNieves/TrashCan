// The startup reader exclusively owns the manifest, art cache and manual
// index until joined. It never calls D3D or the shader compiler. Use a
// dedicated reader so it cannot occupy a pool worker while joining the
// pool's decompression jobs.
static DWORD WINAPI tp_art_reader(void *unused){
    (void)unused;
    tp_art_prime();
    return 0;
}
static int tp_art_parallel_start(void){
    DWORD_PTR mask=0,system=0;
    MEMORYSTATUSEX memory={.dwLength=sizeof(memory)};
    if(!getenv("TP_ART_PRIME") || !getenv("TP_SHADER_BANK") ||
       getenv("TP_ART_SERIAL") || getenv("TP_PREP_SERIAL") || getenv("TP_NO_START_OVERLAP") ||
       !GetProcessAffinityMask(GetCurrentProcess(),&mask,&system) ||
       !GlobalMemoryStatusEx(&memory) || memory.ullAvailPhys<((u64)5<<30))return 0;
    unsigned threads=0;
    for(;mask;mask&=mask-1)++threads;
    return threads>=4;
}
static void tp_art_read_startup(HANDLE *reader){
    if(reader)*reader=CreateThread(NULL,0,tp_art_reader,NULL,0,NULL);
    if(!reader || !*reader)tp_art_prime();
}
static void tp_art_join(HANDLE reader){
    if(!reader)return;
    ULONGLONG start=GetTickCount64();
    WaitForSingleObject(reader,INFINITE);
    CloseHandle(reader);
    if(tp_art.timing)fprintf(stderr,"[tp-art-join] remaining_ms=%llu\n",GetTickCount64()-start);
}
