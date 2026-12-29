// Diagnostic benchmark only. Read all pixels from both source frames and
// the final swapchain buffer. Captures are for inspection, not timing.
struct PixelCheck {
    ComPtr<Tex> buffer;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{},outputLayout{};
    bool resized=false;
    DisplayFilter::Canvas frame{};
    size_t span=0;
    bool enabled=false,dump=false,identity=false,clip=false,geometry=false;
    bool init(ID3D12Device* dev,const D3D12_RESOURCE_DESC& desc,const D3D12_RESOURCE_DESC& out){
        geometry=std::getenv("TP_POSE60")!=nullptr;
        dump=std::getenv("TP_POSE_CAPTURE") && std::getenv("TP_GRID_BENCH") && std::getenv("TP_POSE60");
        identity=std::getenv("TP_POSE_IDENTITY")!=nullptr;
        clip=dump && desc.Width==960 && desc.Height==540 && std::getenv("TP_POSE_CLIP");
        if(!dump && (!std::getenv("LD_FRAME_DUMP") || !std::getenv("TP_GRID_BENCH")))return true;
        UINT64 bytes=0;
        dev->GetCopyableFootprints(&desc,0,1,0,&layout,nullptr,nullptr,&bytes);
        span=(bytes+511u)&~UINT64(511);
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        resized=desc.Width!=out.Width || desc.Height!=out.Height;
        dev->GetCopyableFootprints(&out,0,1,0,&outputLayout,nullptr,nullptr,&bytes);
        d.Width=span*2+bytes;
        d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_READBACK;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        enabled=SUCCEEDED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,
                            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&buffer)));
        return enabled;
    }
    bool want(unsigned id) const {
        return enabled && ((clip && id>=1560 && id<1990) || id==1888 || id==1968 || (dump && (id==1608 || id==1634 ||
            id==1652 || id==1670 || id==1710 || id==1748 || id==1760 || id==1808 || id==1810 || id==1812)));
    }
    bool save(unsigned id,const char *tag,const uint8_t *p){
        char path[96];std::snprintf(path,sizeof(path),"pose_%u_%s.ppm",id,tag);
        FILE* f=std::fopen(path,"wb");if(!f)return false;
        const auto w=layout.Footprint.Width,h=layout.Footprint.Height;
        std::fprintf(f,"P6\n%u %u\n255\n",w,h);
        auto row=std::make_unique<unsigned char[]>(w*3u);
        bool ok=true;
        for(unsigned y=0;y<h && ok;y++,p+=layout.Footprint.RowPitch){
            for(unsigned x=0;x<w;x++)std::memcpy(&row[x*3],p+x*4,3);
            ok=std::fwrite(row.get(),3,w,f)==w;
        }
        return std::fclose(f)==0 && ok;
    }
    void read(List* list,Tex* older,Tex* newer,Tex* presented,Tex* actual,DisplayFilter::Canvas c){
        // For a scaled presentation compare the selected pose, including an
        // intermediate pose, to the real post-resize swap buffer.
        frame=c;
        if(resized)newer=actual;
        UINT64 offset=0;
        for(auto* tex:{older,newer,presented}){
            D3D12_TEXTURE_COPY_LOCATION dst{},src{};
            dst.pResource=buffer.Get();
            dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint=offset==2*span?outputLayout:layout;
            dst.PlacedFootprint.Offset=offset;
            src.pResource=tex;
            src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            transition(list,tex,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
            list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            transition(list,tex,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
            offset+=span;
        }
    }
    unsigned checkResize(const uint8_t *data){
        unsigned errors=0;
        const int sw=layout.Footprint.Width,sh=layout.Footprint.Height;
        const int ow=outputLayout.Footprint.Width,oh=outputLayout.Footprint.Height;
        const auto fetch=[&](int x,int y,int k){
            return data[span+std::clamp(y,0,sh-1)*layout.Footprint.RowPitch+std::clamp(x,0,sw-1)*4+k];
        };
        for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){
            const double u=((x+.5)*frame.clientW/ow-frame.left)/frame.w;
            const double v=((y+.5)*frame.clientH/oh-frame.top)/frame.h;
            auto pixel=data+span*2+y*outputLayout.Footprint.RowPitch+x*4;
            if(u<0||v<0||u>1||v>1){
                errors+=pixel[0]||pixel[1]||pixel[2];continue;
            }
            const double sx=u*sw-.5,sy=v*sh-.5;
            const int a=sx<0?-1:int(sx),b=sy<0?-1:int(sy);
            const double dx=sx-a,dy=sy-b;
            for(int k=0;k<4;k++){
                const double t=(1-dx)*fetch(a,b,k)+dx*fetch(a+1,b,k);
                const double bot=(1-dx)*fetch(a,b+1,k)+dx*fetch(a+1,b+1,k);
                // Account for hardware bilinear weight quantisation and UNORM rounding.
                const double diff=pixel[k]-((1-dy)*t+dy*bot);
                if(diff>2.5||diff< -2.5){errors++;break;}
            }
        }
        return errors;
    }
    bool compare(unsigned id,bool mid){
        void* ptr=nullptr;
        if(FAILED(buffer->Map(0,nullptr,&ptr)))return false;
        auto data=static_cast<const uint8_t*>(ptr);
        if(resized){
            const unsigned errors=checkResize(data);
            D3D12_RANGE empty{};buffer->Unmap(0,&empty);
            std::fprintf(stderr,"[tp-pixels] id=%u mid=%d resized=%ux%u mismatch=%u\n",
                         id,int(mid),outputLayout.Footprint.Width,outputLayout.Footprint.Height,errors);
            return !errors;
        }
        unsigned moving=0,changed=0,different=0,mismatch=0;
        for(unsigned y=0;y<layout.Footprint.Height;++y){
            auto row=data+y*layout.Footprint.RowPitch;
            auto a=reinterpret_cast<const uint32_t*>(row);
            auto b=reinterpret_cast<const uint32_t*>(row+span);
            auto c=reinterpret_cast<const uint32_t*>(row+span*2);
            for(unsigned x=0;x<layout.Footprint.Width;++x){
                bool move=a[x]!=b[x];
                moving+=move;
                changed+=c[x]!=a[x];
                different+=(c[x]!=a[x] && c[x]!=b[x]);
                // A moving object can legitimately cover a stationary pixel only at the half step.
                mismatch+=(!mid || (geometry?identity:!move)) && c[x]!=b[x];
            }
        }
        if(dump && mid && !((clip || save(id,"prev",data)) && save(id,"real",data+span) && save(id,"mid",data+span*2)))mismatch++;
        D3D12_RANGE none{};
        buffer->Unmap(0,&none);
        std::fprintf(stderr,"[tp-pixels] id=%u mid=%d moving=%u changed=%u distinct=%u mismatch=%u\n",
                     id,int(mid),moving,changed,different,mismatch);
        return !mismatch;
    }
};
