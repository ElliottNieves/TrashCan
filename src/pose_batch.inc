/* Bound draw packet lifetime to one uninterrupted, read-only colour set,
 * one pair of attachments and one list. Reorder across banks only. Nothing
 * in the primary bank reads pose output. SRVs and geometry are ring-backed
 * through the command fence. Copy GPU addresses here, never guest pointers.
 * The regular draws all use the same root signature, heaps and topology. */
#include "pose_cpu.h"
#include "frame_rate.h"
enum { TP_POSE_RUN = 128 };
typedef struct tp_pose_packet {
    ID3D12PipelineState *pipeline;
    D3D12_GPU_VIRTUAL_ADDRESS cb, fp;
    D3D12_GPU_DESCRIPTOR_HANDLE textures, sampler;
    D3D12_VERTEX_BUFFER_VIEW vertex;
    D3D12_INDEX_BUFFER_VIEW index;
    D3D12_VIEWPORT vp;
    D3D12_RECT sc;
    UINT stencil, count;
} tp_pose_packet;
static struct {
    int enabled;
    unsigned pending;
    int coverage;
    tp_pose_packet primary[TP_POSE_RUN];
    ID3D12PipelineState *sampled[TP_POSE_RUN];
    D3D12_CPU_DESCRIPTOR_HANDLE color, depth;
    tp_pose_packet packets[TP_POSE_RUN],extra[TP_VIEW_LIMIT-2][TP_POSE_RUN];
    u64 queued, dispatched, runs;
} tp_pose_batch;
static void tp_emit_bank(const tp_pose_packet *packets,unsigned n,int coverage,unsigned bank){
    ID3D12GraphicsCommandList *list=g.list;
    D3D12_CPU_DESCRIPTOR_HANDLE color=tp_twin_rtv(tp_pose_batch.color);
    D3D12_CPU_DESCRIPTOR_HANDLE depth=tp_twin_dsv(tp_pose_batch.depth);
    if(coverage)tp_ms_target(list,bank);
    else list->lpVtbl->OMSetRenderTargets(list,1,&color,FALSE,&depth);
    for(unsigned i=0;i<n;i++){
        const tp_pose_packet *p=&packets[i];
        ID3D12PipelineState *pipeline=coverage?tp_pose_batch.sampled[i]:p->pipeline;
        if(pipeline!=tp_bind.pso){
            list->lpVtbl->SetPipelineState(list,pipeline);
            tp_bind.pso=pipeline;
        }
        if(p->sampler.ptr!=tp_bind.sampler.ptr){
            list->lpVtbl->SetGraphicsRootDescriptorTable(list,2,p->sampler);
            tp_bind.sampler=p->sampler;
        }
        tp_bind_raster(&p->vp,&p->sc,p->stencil);
        list->lpVtbl->SetGraphicsRootConstantBufferView(list,0,p->cb);
        if(p->fp)list->lpVtbl->SetGraphicsRootConstantBufferView(list,4,p->fp);
        /* A batch uses one heap pair and one root signature. Always
         * establish slot 1 after the primary draws and on each change.
         * Compare actual immutable GPU handles, never material IDs. */
        if(!i || tp_legacy_pose_cpu || p->textures.ptr!=p[-1].textures.ptr)
            list->lpVtbl->SetGraphicsRootDescriptorTable(list,1,p->textures);
        list->lpVtbl->IASetVertexBuffers(list,0,1,&p->vertex);
        if(p->index.SizeInBytes){
            list->lpVtbl->IASetIndexBuffer(list,&p->index);
            list->lpVtbl->DrawIndexedInstanced(list,p->count,1,0,0,0);
        }else list->lpVtbl->DrawInstanced(list,p->count,1,0,0);
    }
}
static void tp_emit_poses(void){
    unsigned n=tp_pose_batch.pending;
    if(!n)return;
#ifdef TP_MIRRORS
    // No draw samples another bank. Keep depth, stencil and draw order
    // within each attachment and bind the coverage target once per run.
    if(tp_pose_batch.coverage)tp_emit_bank(tp_pose_batch.primary,n,1,0);
    TP_MIRRORS {
        const tp_pose_packet *p=tp_bank==1?tp_pose_batch.packets:tp_pose_batch.extra[tp_bank-2];
        tp_emit_bank(p,n,0,tp_bank);
        if(tp_pose_batch.coverage)tp_emit_bank(p,n,1,tp_bank);
    }
#else
    tp_emit_bank(tp_pose_batch.packets,n,0,1);
#endif
    tp_pose_batch.pending=0;
    tp_pose_batch.dispatched+=n;
    tp_pose_batch.runs++;
}
/* Called before setting the primary OM target. Bind once per run per bank.
 * A single viewport or PSO change doesn't end a run. tp_bind_raster and
 * tp_bind track the last state actually installed by the secondary bank. */
static int tp_primary_targets(u32 count,const D3D12_CPU_DESCRIPTOR_HANDLE *colors,
            const D3D12_CPU_DESCRIPTOR_HANDLE *depth,int allowed){
    int batch=tp_pose_batch.enabled && allowed && count==1 && depth!=NULL;
    ID3D12PipelineState *sampled=tp_samples && batch ? tp_ms_pipeline() : NULL;
    if(tp_pose_batch.pending && (!batch || tp_pose_batch.pending==TP_POSE_RUN ||
           tp_pose_batch.coverage!=(sampled!=NULL) ||
           tp_pose_batch.color.ptr!=colors[0].ptr || tp_pose_batch.depth.ptr!=depth->ptr))
        tp_emit_poses();
    if(!tp_pose_batch.pending){
        g.list->lpVtbl->OMSetRenderTargets(g.list,count,colors,FALSE,depth);
        if(batch){
            tp_pose_batch.coverage=sampled!=NULL;
            tp_pose_batch.color=colors[0];
            tp_pose_batch.depth=*depth;
        }
    }
    if(sampled)tp_pose_batch.sampled[tp_pose_batch.pending]=sampled;
    return batch;
}
