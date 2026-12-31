/* One renderer thread. Each range is used once. Each texture keeps its
 * page alive until the existing retirement fence and last Release. The
 * page cap bounds fragmentation even after many changes of scene. */
enum { TP_TEX_PAGE_BYTES=8u<<20, TP_TEX_PAGE_COUNT=12 };
static struct {
    ID3D12Heap *heap;
    u32 used,pages,placed,disabled,trace;
} tp_tex_pages;
extern int tp_menu_upload_budget(void);

static void tp_tex_pages_close(void){
    if(tp_tex_pages.heap)tp_tex_pages.heap->lpVtbl->Release(tp_tex_pages.heap);
    memset(&tp_tex_pages,0,sizeof(tp_tex_pages));
}

static int tp_tex_page_next(void){
    if(tp_tex_pages.pages>=TP_TEX_PAGE_COUNT)return 0;
    if(!tp_tex_pages.pages){
        tp_tex_pages.trace=getenv("TP_ART_TIME")!=NULL;
        if(getenv("TP_NO_TEXTURE_PAGES")){tp_tex_pages.disabled=1;return 0;}
    }
    if(!tp_menu_upload_budget())return 0;
    D3D12_HEAP_DESC hd={0};
    hd.SizeInBytes=TP_TEX_PAGE_BYTES;
    hd.Properties.Type=D3D12_HEAP_TYPE_DEFAULT;
    hd.Flags=D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
    ID3D12Heap *page=NULL;
    if(FAILED(g.dev->lpVtbl->CreateHeap(g.dev,&hd,&IID_ID3D12Heap,(void**)&page))){
        tp_tex_pages.disabled=1;
        return 0;
    }
    if(tp_tex_pages.heap)tp_tex_pages.heap->lpVtbl->Release(tp_tex_pages.heap);
    tp_tex_pages.heap=page;
    tp_tex_pages.pages++;
    tp_tex_pages.used=0;
    if(tp_tex_pages.trace)
        fprintf(stderr,"[tp-tex-page] frame=%u pages=%u prior_textures=%u\n",
                g_ld_frames,tp_tex_pages.pages,tp_tex_pages.placed);
    return 1;
}

static ID3D12Resource *tp_tex_place(const D3D12_RESOURCE_DESC *rd){
    if(tp_tex_pages.disabled)return NULL;
    /* A compressed atlas can fit in less memory than a 512px RGBA map.
     * Always check its actual footprint including the entire mip chain. */
    if((rd->Width>512 || rd->Height>512) && rd->Format!=DXGI_FORMAT_BC1_UNORM &&
       rd->Format!=DXGI_FORMAT_BC2_UNORM && rd->Format!=DXGI_FORMAT_BC3_UNORM)return NULL;
    D3D12_RESOURCE_ALLOCATION_INFO info;
    g.dev->lpVtbl->GetResourceAllocationInfo(g.dev,&info,0,1,rd);
    if(!info.SizeInBytes || info.SizeInBytes>(2u<<20) ||
       info.Alignment!=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT)return NULL;
    const u32 align=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    u32 offset=(tp_tex_pages.used+align-1)&~(align-1);
    if(!tp_tex_pages.heap || offset+info.SizeInBytes>TP_TEX_PAGE_BYTES){
        if(!tp_tex_page_next())return NULL;
        offset=0;
    }
    ID3D12Resource *tex=NULL;
    ID3D12Heap *page=tp_tex_pages.heap;
    if(FAILED(g.dev->lpVtbl->CreatePlacedResource(g.dev,page,offset,rd,
              D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&tex))){
        tp_tex_pages.disabled=1;
        return NULL;
    }
    static const GUID owner={0xf18b4473,0xf327,0x4695,{0xaf,0x36,0x4e,0x0e,0x08,0x25,0x69,0x61}};
    if(FAILED(tex->lpVtbl->SetPrivateDataInterface(tex,&owner,(IUnknown*)page))){
        tex->lpVtbl->Release(tex);
        tp_tex_pages.disabled=1;
        return NULL;
    }
    tp_tex_pages.used=offset+(u32)info.SizeInBytes;
    tp_tex_pages.placed++;
    /* Activate before the first write. This single upload feeds every
     * pose and shares no memory with other placements on the page. */
    D3D12_RESOURCE_BARRIER barrier={0};
    barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
    barrier.Aliasing.pResourceAfter=tex;
    g.list->lpVtbl->ResourceBarrier(g.list,1,&barrier);
    return tex;
}
