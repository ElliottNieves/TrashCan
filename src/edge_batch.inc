// Decode independent raw DEFLATE blocks concurrently. Only the caller can
// access guest memory. No worker can publish a result, decrement a counter
// or signal the game. A block is usable only if its request and every input
// byte still match. Unrecognized records use the single-block decoder.
struct EdgeBatch {
    static constexpr unsigned lanes=3, capacity=8;
    static constexpr uint32_t maxMemory=0x30000000u;
    struct Block {
        uint32_t src,stored,size;
        bool compressed,ready;
        char input[65536],output[65536];
    };
    EdgeDecoder decoder;
    Block *blocks=nullptr;
    struct Lane {
        EdgeBatch *owner;
        PTP_WORK work;
        void *state;
    } lane[lanes]{};
    unsigned workers=0;
    uint32_t base=0,length=0,count=0,first=0,used=0;
    volatile LONG cursor=0;
    bool tried=false;
    unsigned batches=0,hits=0;
    const bool trace=std::getenv("TP_TIMELINE")!=nullptr;

    ~EdgeBatch(){
        for(auto &w:lane){
            if(w.work)CloseThreadpoolWork(w.work);
            if(w.state)decoder.release(w.state);
        }
        delete[] blocks;
    }
    static void CALLBACK work(PTP_CALLBACK_INSTANCE,void *context,PTP_WORK){
        auto *w=static_cast<Lane*>(context);
        w->owner->process(w->state);
    }
    void init(){
        tried=true;
        DWORD_PTR mask=0,system=0;
        if(!decoder.state || std::getenv("TP_EDGE_SERIAL") ||
           !GetProcessAffinityMask(GetCurrentProcess(),&mask,&system))return;
        unsigned cpus=0;
        for(;mask;mask&=mask-1)++cpus;
        if(cpus<4)return;
        blocks=new(std::nothrow) Block[capacity];
        if(!blocks)return;
        const unsigned wanted=cpus>=8?3:cpus>=6?2:1;
        for(auto &w:lane){
            w.owner=this;
            w.state=decoder.alloc();
            if(!w.state)break;
            w.work=CreateThreadpoolWork(work,&w,nullptr);
            if(!w.work || ++workers==wanted)break;
        }
    }
    void process(void *state){
        for(;;){
            unsigned i=unsigned(InterlockedIncrement(&cursor)-1);
            if(i>=used)return;
            Block &b=blocks[i];
            if(!b.compressed)continue;
            size_t written=0;
            b.ready=decoder.decode(state,b.input,b.stored,b.output,b.size,&written)==0 &&
                    written==b.size;
        }
    }
    static uint32_t be16(const uint8_t *p){return (uint32_t(p[0])<<8)|p[1];}
    static uint32_t be32(const uint8_t *p){return (be16(p)<<16)|be16(p+2);}
    static uint32_t blockSize(const uint8_t *p){
        const auto n=be16(p);
        return n?n:65536;
    }
    bool plan(const uint8_t *memory,uint32_t limit,uint32_t src,uint32_t n,
              uint32_t size,uint32_t remaining){
        // Version five records have a 16-byte header, an 8-byte table row
        // per block, and 16-byte payload alignment. Only start a new plan
        // at the exact beginning of a validated record.
        if(remaining<3 || remaining>256)return false;
        const uint32_t offset=(16+remaining*8+15)&~15u;
        if(src<0x10000u+offset || src>limit)return false;
        const auto *h=memory+src-offset;
        const uint32_t bytes=be32(h+12);
        if(std::memcmp(h,"segs",4) || be16(h+4)!=5 || be16(h+6)!=remaining ||
           bytes<offset || bytes>limit-(src-offset) || bytes>(17u<<20) ||
           be32(h+20)!=(offset|1u) || blockSize(h+16)!=n || blockSize(h+18)!=size)return false;
        uint32_t decoded=0,at=offset;
        for(unsigned i=0;i<remaining;++i){
            const auto *r=h+16+8*i;
            const uint32_t stored=blockSize(r),raw=blockSize(r+2),pos=be32(r+4);
            if((pos&~1u)!=at || at>bytes || stored>bytes-at || (!(pos&1) && raw!=stored))
                return false;
            at=(at+stored+15)&~15u;
            decoded+=raw;
        }
        if(decoded!=be32(h+8) || at!=bytes)return false;
        base=src-offset;length=bytes;count=remaining;used=0;
        return true;
    }
    bool prepare(const uint8_t *memory,uint32_t limit,uint32_t index){
        if(base>=limit || length>limit-base || index>=count)return false;
        first=index;
        used=count-index<capacity?count-index:capacity;
        unsigned jobs=0;
        for(unsigned i=0;i<used;i++){
            const auto *row=memory+base+16+8*(first+i);
            auto &b=blocks[i];
            const uint32_t pos=be32(row+4);
            b.stored=blockSize(row);b.size=blockSize(row+2);
            b.compressed=pos&1;b.ready=false;
            if(!b.compressed)continue;
            const auto offset=pos&~1u;
            if(offset>=length || b.stored>length-offset)return false;
            b.src=base+offset;
            std::memcpy(b.input,memory+b.src,b.stored);
            ++jobs;
        }
        if(jobs<2)return false;
        ++batches;
        cursor=0;
        const auto helpers=jobs>workers?workers:jobs-1;
        for(unsigned i=0;i<helpers;i++)SubmitThreadpoolWork(lane[i].work);
        process(decoder.state);
        for(unsigned i=0;i<helpers;i++)WaitForThreadpoolWorkCallbacks(lane[i].work,TRUE);
        return true;
    }
    const char *lookup(const uint8_t *memory,uint32_t limit,uint32_t src,uint32_t n,
                       uint32_t size,uint32_t remaining,bool initial){
        if(initial){
            count=0;
            if(!plan(memory,limit,src,n,size,remaining))return nullptr;
        }
        if(!remaining || remaining>count || base>=limit || length>limit-base)return nullptr;
        const unsigned index=count-remaining;
        if(index<first || index>=first+used){
            if(!prepare(memory,limit,index)){count=0;return nullptr;}
        }
        auto &b=blocks[index-first];
        if(!b.ready || b.src!=src || b.stored!=n || b.size!=size ||
           std::memcmp(b.input,memory+src,n)){
            count=0;
            return nullptr;
        }
        ++hits;
        if(trace && !(hits&(hits-1)))
            std::fprintf(stderr,"[tp-edge-batch] workers=%u batches=%u hits=%u\n",workers,batches,hits);
        decoder.verify(b.output,size,b.input,n);
        return b.output;
    }
};

static const char *tp_edge_decode(char *out,uint32_t size,uint32_t src,uint32_t n,
                                  uint32_t remaining,bool initial){
    static thread_local EdgeBatch batch;
    if(!batch.tried)batch.init();
    if(batch.workers){
        const uint32_t limit=ppu_vm_size && ppu_vm_size<EdgeBatch::maxMemory?
                             ppu_vm_size:EdgeBatch::maxMemory;
        if(const auto *cached=batch.lookup(vm_base,limit,src,n,size,remaining,initial))return cached;
    }
    int len=batch.decoder.run(out,int(size),(const char*)vm_base+src,int(n));
    if(len==int(size))return out;
    std::fprintf(stderr,"[edge] inflate produced %d expected %u\n",len,size);
    return nullptr;
}
