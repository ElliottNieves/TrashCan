/* The first 3D scene asks for many independent render targets at once.
 * Reserve unused, fully committed resources during setup on devices with
 * room. No command lists, descriptors or pose pairs exist until first use.
 * A hit transfers the original reference to the normal retirement path. */
extern int tp_menu_spare(unsigned mib);
enum tp_target_type { TP_HALF, TP_RGBA, TP_Z, TP_PACK, TP_FEEDBACK };
static const struct {
    unsigned short width,height;
    unsigned char type,count;
} tp_title_plan[]={
    {320,180,TP_HALF,4}, {640,360,TP_HALF,4}, {640,360,TP_Z,4},
    {960,540,TP_Z,3}, {960,540,TP_RGBA,3}, {640,360,TP_PACK,4},
    {640,360,TP_FEEDBACK,2}, {960,540,TP_PACK,2},
    {512,512,TP_RGBA,1}, {512,512,TP_Z,1}, {512,512,TP_PACK,1},
    {512,768,TP_HALF,2}, {960,768,TP_Z,1},
    {256,256,TP_RGBA,1}, {256,256,TP_Z,1}, {256,256,TP_PACK,1},
    {16,16,TP_RGBA,1}, {16,16,TP_Z,2}, {16,16,TP_PACK,1}
};
enum { TP_TITLE_TYPES=sizeof(tp_title_plan)/sizeof(tp_title_plan[0]) };
typedef struct {
    D3D12_RESOURCE_DESC desc;
    D3D12_RESOURCE_STATES state;
    D3D12_CLEAR_VALUE clear;
    D3D12_HEAP_PROPERTIES heap;
    unsigned count;
    ID3D12Resource *spare[4*TP_VIEW_LIMIT];
} tp_target_stock;
static tp_target_stock tp_title_stock[TP_TITLE_TYPES];
static unsigned tp_title_left,tp_title_begin,tp_title_count;
static int tp_title_trace;

static void tp_title_clear(void){
    if(!tp_title_count)return;
    if(tp_title_trace)fprintf(stderr,"[tp-targets] used=%u unused=%u\n",
        tp_title_count-tp_title_left,tp_title_left);
    for(unsigned i=0;i<TP_TITLE_TYPES;++i){
        tp_target_stock *s=tp_title_stock+i;
        if(tp_title_trace && s->count)
            fprintf(stderr,"[tp-targets] skipped=%u width=%llu height=%u type=%u\n",
                s->count,(unsigned long long)s->desc.Width,s->desc.Height,tp_title_plan[i].type);
        while(s->count){
            ID3D12Resource *r=s->spare[--s->count];
            r->lpVtbl->Release(r);
        }
    }
    tp_title_count=tp_title_left=tp_title_begin=0;
}

static void tp_title_expire(void){
    if(tp_title_count && (!tp_title_left || g_ld_frames>=600 ||
       (tp_title_begin && g_ld_frames-tp_title_begin>=8)))tp_title_clear();
}

static void tp_title_spec(unsigned i){
    tp_target_stock *s=tp_title_stock+i;
    memset(s,0,sizeof *s);
    s->heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC *d=&s->desc;
    d->Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d->Width=tp_title_plan[i].width*tp_scale;
    d->Height=tp_title_plan[i].height*tp_scale;
    d->DepthOrArraySize=d->MipLevels=d->SampleDesc.Count=1;
    switch(tp_title_plan[i].type){
    case TP_Z:
        d->Format=DXGI_FORMAT_R32G8X24_TYPELESS;
        d->Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        s->clear.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        s->clear.DepthStencil.Depth=1.f;
        s->state=D3D12_RESOURCE_STATE_DEPTH_WRITE;
        break;
    case TP_PACK:
        d->Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        d->Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        s->heap.CreationNodeMask=s->heap.VisibleNodeMask=1;
        s->state=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        break;
    case TP_FEEDBACK:
        // Feedback requests use GetDesc on an existing colour texture.
        // Its alignment is explicit even for a default allocation.
        d->Alignment=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
        d->Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        s->state=D3D12_RESOURCE_STATE_COPY_DEST;
        break;
    default:
        d->Format=tp_title_plan[i].type==TP_RGBA ?
            DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
        d->Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        s->clear.Format=d->Format;
        s->state=D3D12_RESOURCE_STATE_RENDER_TARGET;
        break;
    }
}

static void tp_title_prepare(ID3D12Device *dev){
    tp_title_clear();
    if(!tp_banks || tp_banks>TP_VIEW_LIMIT || !tp_scale || tp_scale>4 ||
       getenv("TP_NO_TITLE_TARGETS") || !tp_menu_spare(2048))return;
    // Leave at least 2 GiB for artwork, subsequent stages and the desktop.
    // Stop at 4 GiB even on a large adapter with a high view count.
    const u64 limit=4ull<<30;
    u64 bytes=0;
    for(unsigned i=0;i<TP_TITLE_TYPES;++i){
        tp_title_spec(i);
        D3D12_RESOURCE_ALLOCATION_INFO info={0};
        dev->lpVtbl->GetResourceAllocationInfo(dev,&info,0,1,&tp_title_stock[i].desc);
        unsigned n=tp_banks*tp_title_plan[i].count;
        if(!n || n>4*TP_VIEW_LIMIT || !info.SizeInBytes ||
           info.SizeInBytes>(limit-bytes)/n)return;
        bytes+=n*info.SizeInBytes;
    }
    const unsigned mib=(unsigned)((bytes+1048575)>>20);
    if(!tp_menu_spare(2048+mib))return;
    tp_title_trace=getenv("TP_TIMELINE")!=NULL;
    for(unsigned i=0;i<TP_TITLE_TYPES;++i){
        tp_target_stock *s=tp_title_stock+i;
        for(unsigned n=tp_banks*tp_title_plan[i].count;n;--n){
            ID3D12Resource *r=NULL;
            if(FAILED(dev->lpVtbl->CreateCommittedResource(dev,&s->heap,D3D12_HEAP_FLAG_NONE,
                &s->desc,s->state,s->clear.Format?&s->clear:NULL,&IID_ID3D12Resource,(void**)&r))){
                tp_title_clear();
                return;
            }
            s->spare[s->count++]=r;
            ++tp_title_count;
            ++tp_title_left;
        }
    }
    if(tp_title_trace)fprintf(stderr,"[tp-targets] prepared=%u mib=%u\n",tp_title_count,mib);
}

static HRESULT tp_title_create(ID3D12Device *dev,const D3D12_HEAP_PROPERTIES *heap,
        D3D12_HEAP_FLAGS flags,const D3D12_RESOURCE_DESC *desc,D3D12_RESOURCE_STATES state,
        const D3D12_CLEAR_VALUE *clear,REFIID iid,void **out){
    if(tp_title_left && flags==D3D12_HEAP_FLAG_NONE && iid==&IID_ID3D12Resource){
        for(unsigned i=0;i<TP_TITLE_TYPES;++i){
            tp_target_stock *s=tp_title_stock+i;
            const D3D12_RESOURCE_DESC *d=&s->desc;
            if(!s->count || s->state!=state || d->Width!=desc->Width ||
               d->Height!=desc->Height || d->Format!=desc->Format ||
               d->Dimension!=desc->Dimension || d->Alignment!=desc->Alignment ||
               d->DepthOrArraySize!=desc->DepthOrArraySize || d->MipLevels!=desc->MipLevels ||
               d->Flags!=desc->Flags || d->Layout!=desc->Layout ||
               d->SampleDesc.Count!=desc->SampleDesc.Count || d->SampleDesc.Quality!=desc->SampleDesc.Quality ||
               memcmp(heap,&s->heap,sizeof *heap) ||
               !!clear!=!!s->clear.Format || (clear && memcmp(clear,&s->clear,sizeof *clear)))continue;
            *out=s->spare[--s->count];
            --tp_title_left;
            if(!tp_title_begin && tp_title_plan[i].type==TP_HALF)tp_title_begin=g_ld_frames;
            return S_OK;
        }
    }
    HRESULT hr=dev->lpVtbl->CreateCommittedResource(dev,heap,flags,desc,state,clear,iid,out);
    if(hr==E_OUTOFMEMORY && tp_title_left){
        // Other processes can change the adapter budget after startup.
        tp_title_clear();
        hr=dev->lpVtbl->CreateCommittedResource(dev,heap,flags,desc,state,clear,iid,out);
    }
    return hr;
}
