// Sample the accepted pose path at each requested phase. No additional history
// queries, object matches, guest frames or GPU upload-heap reads. A cut
// already rejected by the 60 Hz renderer stays a cut for every pose.
{
    const u64 vbStart=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE;
    const u64 cbStart=g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+g.cb_used-CB_BLOCK_ALIGNED;
    const u64 fpStart=ld_fp_constants_buffered()?
        g.ps_cb->lpVtbl->GetGPUVirtualAddress(g.ps_cb)+ps_cb_offset:0;
    TP_MIRRORS {
        tp_pose_packet *queued=NULL;
        if(tp_queue_this){
            queued=packet;
            if(tp_bank>1){
                queued=&tp_pose_batch.extra[tp_bank-2][tp_pose_batch.pending];
                *queued=*packet;
                queued->textures=tp_twin_table(table);
            }
        }else{
            D3D12_CPU_DESCRIPTOR_HANDLE colors[4],zd={0};
            colors[0]=tp_twin_rtv(rtv);
            for(u32 r=1;r<n_mrt;r++)colors[r]=tp_twin_rtv(rtv_handle(LD_SWAP_BUFFERS+mrt[r]));
            if(have_dsv)zd=tp_twin_dsv(dsv);
            g.list->lpVtbl->OMSetRenderTargets(g.list,n_mrt,colors,FALSE,have_dsv?&zd:NULL);
            g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,1,tp_twin_table(table));
            if(vtex_mask)g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,3,tp_twin_table(vtex_table));
        }
        const u32 bankOffset=(tp_bank-1)*TP_SKIN_BYTES;
        const float ratio=tp_ratios[tp_bank]>0?tp_ratios[tp_bank]:tp_pose_ratio(tp_bank,tp_banks);
        if(packet->cb!=cbStart){
            if(tp_bank!=1){
                float sample[48];
                tp_pose_segment(sample,m,pose,48,ratio);
                tp_cb_upload(g.cb_mapped+tp_bank*CB_RING_BYTES+g.cb_used-CB_BLOCK_ALIGNED,
                             pso,xf,sample);
            }
            if(queued)queued->cb=cbStart+tp_bank*CB_RING_BYTES;
            else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,0,cbStart+tp_bank*CB_RING_BYTES);
        }
        if(packet->vertex.BufferLocation!=vbv.BufferLocation){
            u32 offset=(u32)(packet->vertex.BufferLocation-vbStart);
            void *dest=g.vb_mapped+VERT_BUFFER_SIZE+offset+bankOffset;
            if(tp_bank==1)memcpy(dest,tp_pose_scratch+offset,(size_t)draw_vb_bytes);
            else tp_pose_segment(dest,vertex_data,tp_pose_scratch+offset,(u32)draw_vb_bytes/4,ratio);
            D3D12_VERTEX_BUFFER_VIEW buffer=packet->vertex;
            buffer.BufferLocation+=bankOffset;
            if(queued)queued->vertex=buffer;
            else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&buffer);
        }
        if(packet->fp && packet->fp!=fpStart){
            u32 offset=(u32)(packet->fp-vbStart),slots=g.fp_constants.count;
            u8 *dest=g.vb_mapped+VERT_BUFFER_SIZE+offset+bankOffset;
            const u8 *half=tp_pose_scratch+offset;
            memcpy(dest,half,(slots+1)*16);
            if(tp_bank!=1)tp_pose_segment(dest,tp_fp_endpoint,half,slots*4,ratio);
            if(slots==26 && hk_line_draw==1){
                if(tp_bank==1)memcpy(dest+432,half+432,80);
                else tp_pose_segment(dest+432,hk_line_view,half+432,20,ratio);
            }
            if(queued)queued->fp=packet->fp+bankOffset;
            else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,4,packet->fp+bankOffset);
        }
        if(queued)continue;
        if(indexed)g.list->lpVtbl->DrawIndexedInstanced(g.list,n_tri,1,0,0,0);
        else g.list->lpVtbl->DrawInstanced(g.list,n_tri,1,0,0);
        if(tp_samples)tp_ms_draw(g.list,tp_bank,pso,indexed,n_tri);
    }
}
