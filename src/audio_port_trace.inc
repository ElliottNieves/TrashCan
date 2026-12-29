/* Optional QPC trace, in the same clock domain as audio-events.csv.
 * Producers publish metadata only. The mixer alone owns the file, and
 * writes after the guest event, outside the port mutex. */
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
_Static_assert(VM_AUDIO_BASE==0x58000000u && VM_AUDIO_SIZE==0x01000000u,
               "Review the address filter in audio_clock.cmake");
enum { TP_PORT_SLOTS=32 };
static struct {
    volatile LONG state; /* 0 free, 1 writer, 2 ready */
    long long start,end;
    unsigned ea,size,image,pc,nonzero;
} tp_port_put[TP_PORT_SLOTS];
static volatile LONG tp_port_on,tp_port_next,tp_port_lost;
static _Thread_local FILE *tp_port_log;
static _Thread_local struct {
    LARGE_INTEGER start,end,clear;
    unsigned ea,size;
    unsigned long long index;
} tp_port_read[CELL_AUDIO_PORT_MAX];

long long tp_port_put_begin(void){
    if(!InterlockedCompareExchange(&tp_port_on,0,0))return 0;
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    return q.QuadPart;
}
void tp_port_put_done(long long begin,uint32_t ea,uint32_t size,const uint8_t *ls,unsigned image,unsigned pc){
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    unsigned slot=(unsigned)InterlockedIncrement(&tp_port_next)%TP_PORT_SLOTS;
    if(InterlockedCompareExchange(&tp_port_put[slot].state,1,0)!=0){
        InterlockedIncrement(&tp_port_lost); return;
    }
    /* Each bit covers a 256-frame 8-channel block of the local source,
     * relative to this PUT. Ignore the sign of big-endian +/- zero.
     * Never sample shared destination memory on either thread. */
    unsigned nz=0;
    for(unsigned i=0;i<size && i<16384u;i+=8192u){
        unsigned end=size-i<8192u?size:i+8192u;
        for(unsigned j=i;j<end;j++){
            if(ls[j] & ((j&3u)?0xffu:0x7fu)){nz|=1u<<(i/8192u);break;}
        }
    }
    tp_port_put[slot].start=begin;
    tp_port_put[slot].end=q.QuadPart;
    tp_port_put[slot].ea=ea;
    tp_port_put[slot].size=size;
    tp_port_put[slot].image=image;
    tp_port_put[slot].pc=pc;
    tp_port_put[slot].nonzero=nz;
    InterlockedExchange(&tp_port_put[slot].state,2);
}
static void tp_port_begin(void){
    if(!tp_audio.log)return;
    tp_port_log=fopen("audio-port.csv","a");
    if(!tp_port_log)return;
    fprintf(tp_port_log,"start,%lld,%lld\n",tp_audio.start.QuadPart,tp_audio.hz.QuadPart);
    InterlockedExchange(&tp_port_on,1);
}
static void tp_port_read_begin(unsigned p,unsigned ea,unsigned size,unsigned long long index){
    tp_port_read[p].ea=ea;
    tp_port_read[p].size=size;
    tp_port_read[p].index=index;
    QueryPerformanceCounter(&tp_port_read[p].start);
}
static void tp_port_drain(unsigned long long block){
    for(unsigned p=0;p<CELL_AUDIO_PORT_MAX;p++)if(tp_port_read[p].size){
        fprintf(tp_port_log,"read,%lld,%lld,%u,%u,%llu,%llu,%lld\n",
                tp_port_read[p].start.QuadPart,tp_port_read[p].end.QuadPart,
                tp_port_read[p].ea,tp_port_read[p].size,block,tp_port_read[p].index,
                tp_port_read[p].clear.QuadPart);
        tp_port_read[p].size=0;
    }
    for(unsigned i=0;i<TP_PORT_SLOTS;i++){
        if(InterlockedCompareExchange(&tp_port_put[i].state,3,2)!=2)continue;
        fprintf(tp_port_log,"put,%lld,%lld,%u,%u,%u,%u,%u\n",
                tp_port_put[i].start,tp_port_put[i].end,tp_port_put[i].ea,tp_port_put[i].size,
                tp_port_put[i].image,tp_port_put[i].pc,tp_port_put[i].nonzero);
        InterlockedExchange(&tp_port_put[i].state,0);
    }
    LONG lost=InterlockedExchange(&tp_port_lost,0);
    if(lost)fprintf(tp_port_log,"lost,%ld\n",lost);
    if(!(block&127u))fflush(tp_port_log);
}
static void tp_port_end(void){
    InterlockedExchange(&tp_port_on,0);
    if(tp_port_log){tp_port_drain(0);fclose(tp_port_log);tp_port_log=NULL;}
}
#else
long long tp_port_put_begin(void){return 0;}
void tp_port_put_done(long long begin,uint32_t ea,uint32_t size,const uint8_t *ls,unsigned image,unsigned pc){}
#endif
