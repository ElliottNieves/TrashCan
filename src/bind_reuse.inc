/* A regular draw sets a fixed heap pair, root signature and triangle list.
 * Pose draws bind different RTV/DSV, SRV, vertex and constant buffers. Those
 * bindings are never cached here. All state belongs to this command list. */
static struct {
    int enabled, valid;
    ID3D12PipelineState *pso;
    D3D12_GPU_DESCRIPTOR_HANDLE sampler;
    D3D12_VIEWPORT viewport;
    D3D12_RECT scissor;
    UINT stencil;
    u64 draws, reused, same_pso;
} tp_bind;

static void tp_bind_begin(int reference) {
    memset(&tp_bind,0,sizeof(tp_bind));
    tp_bind.enabled=getenv("TP_BIND_REUSE")!=NULL && !reference;
    if (tp_bind.enabled) fprintf(stderr,"[tp-bind] reuse enabled\n");
}

static void tp_bind_reset(void) {
    tp_bind.valid=0;
}

static void tp_bind_raster(const D3D12_VIEWPORT *vp,const D3D12_RECT *sc,UINT stencil) {
    if (!tp_bind.valid || memcmp(vp,&tp_bind.viewport,sizeof(*vp))) {
        g.list->lpVtbl->RSSetViewports(g.list,1,vp);
        tp_bind.viewport=*vp;
    }
    if (!tp_bind.valid || memcmp(sc,&tp_bind.scissor,sizeof(*sc))) {
        g.list->lpVtbl->RSSetScissorRects(g.list,1,sc);
        tp_bind.scissor=*sc;
    }
    if (!tp_bind.valid || tp_bind.stencil!=stencil) {
        g.list->lpVtbl->OMSetStencilRef(g.list,stencil);
        tp_bind.stencil=stencil;
    }
}
