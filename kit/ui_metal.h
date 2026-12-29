// Preserve the opacity contour, original placement, and the dark-to-light
// silver ramp of the US stage labels, BOSS header and countdown digits.
// Recover the bevel from distance to the silhouette instead of enlarging
// each BC block's individual highlight. Only silver regions use this pass.
static void silver(vector<Pixel>& pixels,int w,int h,const string& label){
    bool header=label=="hud/Boss_info_us";
    bool stage=label.rfind("hud/Stage",0)==0 && label.find("_start_us")!=string::npos;
    bool digit=label.size()==10 && label.rfind("hud/Boss_",0)==0 &&
        label[9]>='0' && label[9]<='9';
    if(!stage&&!digit&&!header&&label!="hud/Boss_us")return;
    int stop=header?140*h/256:h;
    int top=stop,bot=-1;
    for(int y=0;y<stop;y++){
        int count=0;
        for(int x=0;x<w;x++)count+=pixels[y*w+x][3]>=210;
        if(count>5){top=min(top,y);bot=y;}
    }
    if(bot-top<64)return;
    float radius=clamp((bot-top)*(digit?.056f:.064f),5.f,28.f);
    int y0=max(1,top-4),y1=min(stop-1,bot+5);
    vector<float> dist(w*stop);
    for(int y=y0;y<y1;y++)for(int x=0;x<w;x++){
        int i=y*w+x;
        int a=pixels[i][3];
        dist[i]=a<128?a/255.f:radius+16.f;
    }
    for(int step:{1,-1}){
        int offset=step*w;
        for(int y=step>0?y0:y1-1;y>=y0&&y<y1;y+=step){
            for(int x=step>0?1:w-2;x>0&&x<w-1;x+=step){
                int i=y*w+x;
                dist[i]=min({dist[i],dist[i-step]+1,dist[i-offset]+1,
                    dist[i-offset-1]+1.414214f,dist[i-offset+1]+1.414214f});
            }
        }
    }
    // Stabilise the surface normals without moving any opacity edges.
    vector<float> smoothed(dist);
    for(int pass=0;pass<10;pass++){
        for(int y=y0;y<y1;y++)for(int x=1;x<w-1;x++){
            int i=y*w+x;
            smoothed[i]=(dist[i]*4+dist[i-1]+dist[i+1]+dist[i-w]+dist[i+w])*.125f;
        }
        swap(smoothed,dist);
    }
    auto ease=[](float v){v=clamp(v,0.f,1.f);return v*v*(3-2*v);};
    for(int y=y0;y<y1;y++){
        float t=float(y-top)/(bot-top);
        float base=88+123*ease((t-.12f)*1.23f);
        for(int x=1;x<w-1;x++){
            int i=y*w+x;
            auto& p=pixels[i];
            if(p[3]<2)continue;
            int s=min({4,x,w-1-x,y,stop-1-y});
            Vec n=unit({dist[i+s]-dist[i-s],dist[i+w*s]-dist[i-w*s]});
            float z=dist[i]/radius;
            float light=.61f*n.x+.83f*n.y;
            float hot=ease((light+.45f)*.85f);
            float rim=54+12*max(0.f,-light)+204*hot;
            float blend=ease((z-.35f)/.98f);
            float tone=rim+(base-rim)*blend;
            // Preserve a small contribution from the source gradient on
            // the flat face. Matte and the next line of text are untouched.
            for(int c=0;c<3;c++)p[c]=u8(clamp(tone+(p[c]-tone)*.12f*blend+(c==2?2.f:0.f)+.5f,0.f,255.f));
        }
    }
}
