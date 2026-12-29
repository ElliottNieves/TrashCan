#include "fifo_publish.h"
void tp_copy_unreserved(uint8_t *dst,const uint8_t *src,uint32_t size,uint32_t ea){
    if(tp_dispatch_bin==0x664d80 && size>=8 && size<=16384 && !(ea&3u)){
        static __declspec(thread) int legacy=-1;
        if(legacy<0)legacy=getenv("TP_LEGACY_FIFO_COPY")!=NULL;
        uint32_t room=0;
        uint32_t io=legacy?UINT32_MAX:gcm_ea2io_range(ea,&room);
        if(io!=UINT32_MAX && size<=room && io<s_config.ioSize && size<=s_config.ioSize-io &&
           ea==s_config.ioAddress+io){
            uint32_t at=tp_copy_fifo_packet(dst,src,size,io);
            static __declspec(thread) unsigned count,protected_count;
            count++;
            if(at!=UINT32_MAX)protected_count++;
            if((count&(count-1))==0)
                fprintf(stderr,"[tp-fifo-copy] tid=%lu copies=%u published=%u size=%u offset=%u\n",
                        GetCurrentThreadId(),count,protected_count,size,at);
            return;
        }
    }
    memcpy(dst,src,size);
}
