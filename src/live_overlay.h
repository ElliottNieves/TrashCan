#pragma once
#include "overlay_art.h"
struct LiveOverlay {
    DisplayFilter pass;
    ULONG_PTR gdiplus=0;
    ComPtr<Tex> image,upload;
    std::unique_ptr<BYTE[]> canvas;
    OverlayFonts fonts;
    BYTE *mapped=nullptr;
    bool available=false,dirty=true,announced=false;
    unsigned version=0,lastID=0,samples=0,sources=0;
    Tick start=0,previous=0,largest=0;
    double fps=0,sourceFps=0,peak=0;
    int paintedWidth=0,paintedHeight=0,paintedPage=-1,paintedRow=-1;
    static constexpr unsigned pitch=tp_live::panelW*4;
    ~LiveOverlay(){
        if(available)tp_live::state().ready=false;
        if(mapped)upload->Unmap(0,nullptr);
        fonts=OverlayFonts{};
        if(gdiplus)Gdiplus::GdiplusShutdown(gdiplus);
    }
    bool init(ID3D12Device *dev,IDXGISwapChain3 *swap,unsigned w,unsigned h,int cap,bool tearing,unsigned sceneHeight){
        using namespace tp_live;
        if(!interactive())return true;
        Gdiplus::GdiplusStartupInput si;
        if(Gdiplus::GdiplusStartup(&gdiplus,&si,nullptr)!=Gdiplus::Ok)return false;
        if(!pass.init(dev,swap,w,h,1,DXGI_FORMAT_R8G8B8A8_UNORM,true))return false;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width=panelW;d.Height=panelH;d.DepthOrArraySize=d.MipLevels=1;
        d.SampleDesc.Count=1;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COMMON,
                    nullptr,IID_PPV_ARGS(&image))))return false;
        heap.Type=D3D12_HEAP_TYPE_UPLOAD;d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=pitch*panelH;d.Height=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;d.Format=DXGI_FORMAT_UNKNOWN;
        if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,
                    nullptr,IID_PPV_ARGS(&upload))))return false;
        D3D12_RANGE empty{};
        if(FAILED(upload->Map(0,&empty,reinterpret_cast<void**>(&mapped))))return false;
        canvas=std::make_unique<BYTE[]>(pitch*panelH);
        // Pay the first font lookup and rasterizer startup before play.
        {
            Gdiplus::Bitmap bitmap(313,70,pitch,PixelFormat32bppPARGB,canvas.get());
            Gdiplus::Graphics graphics(&bitmap);
            OverlayArt{graphics,fonts,-1,-1,-1}.paint(313,70,false,0,0,0,false);
        }
        dev->CreateShaderResourceView(image.Get(),nullptr,pass.inputs->GetCPUDescriptorHandleForHeapStart());
        auto &s=state();
        s.rate=std::min(cap,s.launchRate);s.maxRate=cap;s.vrrSupport=tearing;s.vrr=tearing && option("TP_VRR");
        if(option("TP_DETAILED_FPS"))s.counter=2;
        s.outputWidth=int(w);s.outputHeight=int(h);
        s.height=int(sceneHeight);s.window=pass.window;available=true;s.ready=true;
        return true;
    }
    void completed(unsigned id,Tick stamp,Tick hz,HRESULT status){
        // Count only successful, non-occluded Present calls. Includes time
        // spent waiting on DXGI. This is not a monitor scan-out measurement.
        if(!available)return;
        if(status!=S_OK || !previous || stamp-previous>hz*2){
            previous=start=status==S_OK?stamp:0;
            samples=sources=0;largest=0;lastID=id;
            fps=sourceFps=peak=0;dirty=true;return;
        }
        if(!announced){
            auto &s=tp_live::state();
            std::fprintf(stderr,"[tp-overlay] presenting counter=%s cap=%d fullscreen=%d drops=%d boss=%d vibration=%d\n",
                s.counter==2?"detailed":s.counter==1?"compact":"off",s.rate.load(),int(s.fullscreen.load()),
                int(s.drops.load()),int(s.boss.load()),int(s.motors.load()));
            announced=true;
        }
        ++samples;
        if(id!=lastID)++sources;
        lastID=id;largest=std::max(largest,stamp-previous);previous=stamp;
        if(stamp-start>=hz/2){
            double perSecond=double(hz)/double(stamp-start);
            fps=samples*perSecond;sourceFps=sources*perSecond;peak=1000.*largest/hz;
            auto &s=tp_live::state();
            if(!s.open){
                s.reportFps=unsigned(fps*10+.5);
                s.reportSource=unsigned(sourceFps*10+.5);
                s.reportPeak=unsigned(peak*10+.5);
            }
            start=stamp;samples=sources=0;largest=0;dirty=true;
        }
    }
    void draw(ID3D12Device *dev,List *list,Tex *back,const DisplayFilter::Canvas& c){
        using namespace tp_live;
        if(!available)return;
        auto &s=state();
        const bool menu=s.open;
        const int mode=s.counter;
        if(!menu && !mode)return;
        const unsigned rev=s.revision.load();
        const int page=menu?s.page.load():-1;
        const int row=menu?std::clamp(s.row.load(),0,lastRow(page)):-1;
        int w=menu?panelW:mode==1?313:644,h=menu?panelHeight(page):70;
        const bool same=rev==version && paintedWidth==w && paintedHeight==h && page==paintedPage;
        const unsigned volumes=page==Sound?s.volumeRows.exchange(0):0;
        const bool update=dirty || !same || paintedRow!=row || volumes;
        if(update){
            // A held volume key updates one strip. If the selection, another
            // level or the stats also changed, render the full pending state.
            const bool volumeOnly=volumes && !dirty && same && paintedRow==row && volumes==(1u<<row);
            const bool partial=menu && same && (!volumes || volumeOnly);
            const bool statsOnly=partial && !volumeOnly && paintedRow==row;
            const int first=volumeOnly?rowTop(row)-1:partial?84:0;
            const int rows=volumeOnly?62:statsOnly?52:partial?rowTop(visible(page))+119-first:h;
            {
                Gdiplus::Bitmap bitmap(w,h,pitch,PixelFormat32bppPARGB,canvas.get());
                Gdiplus::Graphics graphics(&bitmap);
                OverlayArt painter{graphics,fonts,page,row,partial?paintedRow:-1};
                painter.paint(w,h,menu,fps,sourceFps,peak,statsOnly,volumeOnly);
            }
            for(int y=0;y<rows;y++)std::memcpy(mapped+y*pitch,canvas.get()+(first+y)*pitch,w*4);
            D3D12_TEXTURE_COPY_LOCATION dst{},src{};
            dst.pResource=image.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            src.pResource=upload.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            src.PlacedFootprint.Footprint={DXGI_FORMAT_B8G8R8A8_UNORM,UINT(w),UINT(rows),1,pitch};
            transition(list,image.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
            list->CopyTextureRegion(&dst,0,first,0,&src,nullptr);
            transition(list,image.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            dirty=false;version=rev;paintedWidth=w;paintedHeight=h;
            paintedPage=page;paintedRow=row;
        }else transition(list,image.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float width=c.w,height=c.h;
        const float margin=std::min(width,height)*.026f;
        const float scale=menu?std::min(.9f*width/w,std::min(.88f*height/h,std::max(.54f,.59f*height/panelH)))
                              :std::min(.92f*width/w,std::max(.62f,height/1470.f));
        float x=c.left+(menu?width-w*scale-margin:height*.016f);
        float y=c.top+(menu?margin:height*.016f);
        if(menu){s.left=int(x);s.top=int(y);s.width=int(w*scale);s.tall=int(h*scale);}
        float dx=pass.width/c.clientW,dy=pass.height/c.clientH;
        D3D12_VIEWPORT vp{x*dx,y*dy,w*scale*dx,h*scale*dy,0,1};
        struct {float u,v,du,dv;unsigned mode;} args{float(w)/panelW,float(h)/panelH,1.f/panelW,1.f/panelH,2};
        auto rtv=pass.outputs->GetCPUDescriptorHandleForHeapStart();
        dev->CreateRenderTargetView(back,nullptr,rtv);
        transition(list,back,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);
        pass.triangle(list,pass.inputs.Get(),rtv,&args,&vp);
        transition(list,back,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);
        transition(list,image.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
    }
};
