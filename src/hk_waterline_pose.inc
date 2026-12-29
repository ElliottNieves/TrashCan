/* The original b1 has 26 guest float4s, fp_alpha, and 80 bytes of aligned
 * padding. Give the secondary composite its own matching profile. */
if(hk_line_draw==1 && hk_line_frame==g_ld_frames && g.fp_constants.count==26 &&
   ld_fp_constants_buffered() && !tp_identity &&
   memcmp(hk_line_view,hk_line_view+1,sizeof(hk_waterline))){
    u32 pos=(tp_pose_vb+255u)&~255u;
    if(pos+512<=TP_SKIN_BYTES){
        u8 *dst=tp_pose_upload+pos;
        memcpy(dst,g.fp_constants.values,416);
        memset(dst+416,0,16);
        memcpy(dst+416,&g.fp_alpha_ref,sizeof(g.fp_alpha_ref));
        memcpy(dst+432,hk_line_view+1,80);
        D3D12_GPU_VIRTUAL_ADDRESS fp=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+pos;
        if(packet)packet->fp=fp;
        else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,4,fp);
        tp_pose_vb=pos+512;
    }
}
