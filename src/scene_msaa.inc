#define TP_SCENE_MSAA 1
static int tp_samples;
static D3D12_CPU_DESCRIPTOR_HANDLE tp_scene_rtv,tp_scene_dsv;
extern int tp_ms_start(void);
extern void tp_ms_prepare(ID3D12Device*,unsigned,unsigned,unsigned);
extern void tp_ms_stop(void);
extern void tp_ms_read(ID3D12GraphicsCommandList*,ID3D12Resource*);
extern void tp_ms_color_clear(void);
extern void tp_ms_depth_clear(ID3D12GraphicsCommandList*,unsigned,float,unsigned char);
extern void tp_ms_compile(ID3D12Device*,unsigned,ID3D12PipelineState*,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*);
static void tp_emit_poses(void);
extern ID3D12PipelineState *tp_ms_pipeline(void);
extern void tp_ms_target(ID3D12GraphicsCommandList*,unsigned);
extern int tp_ms_choose(ID3D12Device*,ID3D12GraphicsCommandList*,ID3D12Resource**,unsigned,
                        unsigned,ID3D12PipelineState*,int,int,void (*)(void));
extern void tp_ms_draw(ID3D12GraphicsCommandList*,unsigned,ID3D12PipelineState*,int,unsigned);
static int tp_ms_select(u32 target,u32 zslot,u32 mrt,u32 slot,ID3D12PipelineState *pipeline){
    const int scene=g.surfaces[target].offset==0x06839000 && !g.surfaces[target].location;
    const int z=zslot && g.zdepths[zslot-1].offset==0x06a59000 && !g.zdepths[zslot-1].location;
    ID3D12Resource *sources[TP_VIEW_LIMIT]={g.surfaces[target].tex};
    int valid=scene && z && mrt==1;
    if(valid){
        TP_MIRRORS {
            sources[tp_bank]=tp_twin(sources[0]);
            if(!sources[tp_bank])valid=0;
        }
    }
    int selected=tp_ms_choose(g.dev,g.list,valid?sources:NULL,tp_pose_on?tp_banks:1,
                              slot,pipeline,scene,z,tp_emit_poses);
    // Stop resolving mirrored targets and creating variants after a
    // permanent fallback. Resources already in use stay until shutdown.
    if(selected<0)tp_samples=0;
    return selected;
}
