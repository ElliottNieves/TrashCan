#pragma once
// Result-panel lettering. The small BC1 labels have an opaque, block-shaped
// grey fringe. Fit the two sizes to their own original ink bounds. Each S
// is a separate overlapping letter, in the same back-to-front order.
struct RankInk {
    using Path=vector<Vec>;
    vector<Path> paths;
    Pixel ink;
    void curve(Vec a,Vec b,Vec c){
        auto& points=paths.back();
        Vec p=points.back();
        for(int i=1;i<=24;i++){
            float t=i/24.f,s=1-t;
            points.push_back(p*(s*s*s)+a*(3*s*s*t)+b*(3*s*t*t)+c*(t*t*t));
        }
    }
    void line(Vec p){paths.back().push_back(p);}
    explicit RankInk(char ch){
        switch(ch){
        case 'A':
            ink={255,85,0,255};
            paths={{{0,100},{34,0},{66,0},{100,100},{68,100},{64,85},{36,85},{32,100}},
                   {{41,64},{50,33},{59,64}}};break;
        case 'B':
            ink={255,174,0,255};
            paths={{{0,100},{0,0},{58,0}}};
            curve({82,0},{95,9},{95,26});
            curve({95,37},{90,43},{82,47});
            curve({95,51},{100,59},{100,72});
            curve({100,92},{83,100},{59,100});
            for(float y:{22.f,60.f}){
                paths.push_back({{36,y},{49,y}});
                float x=y==22?61:65;
                curve({x,y},{x,y+3},{x,y+7.5f});
                curve({x,y+13},{x-3,y+15},{49,y+15});
                line({36,y+15});
            }break;
        case 'C':
            ink={69,184,0,255};
            paths={{{100,32},{66,39}}};
            curve({64,28},{60,24},{52,24});
            curve({39,24},{36,33},{36,50});
            curve({36,68},{39,76},{52,76});
            curve({61,76},{65,71},{67,57});line({100,65});
            curve({96,89},{80,100},{51,100});
            curve({17,100},{0,82},{0,50});
            curve({0,18},{19,0},{51,0});
            curve({79,0},{95,10},{100,32});break;
        case 'D':
            ink={8,147,131,255};
            paths={{{0,100},{0,0},{48,0}}};
            curve({83,0},{100,15},{100,50});
            curve({100,84},{84,100},{48,100});
            paths.push_back({{37,75},{37,25},{42,25}});
            curve({60,25},{63,32},{63,50});
            curve({63,69},{60,75},{42,75});break;
        case 'E':
            ink={90,12,156,255};
            paths={{{0,100},{0,0},{98,0},{98,24},{38,24},{38,37},{94,37},{94,58},
                    {38,58},{38,75},{100,75},{100,100}}};break;
        case 'S':
            ink={255,149,0,255};
            paths={{{98,30},{64,32}}};
            curve({62,23},{58,20},{48,20});curve({39,20},{36,23},{36,27});
            curve({36,38},{100,31},{100,67});curve({100,89},{81,100},{51,100});
            curve({16,100},{3,89},{0,65});line({35,63});
            curve({36,74},{43,78},{53,78});curve({61,78},{66,76},{66,71});
            curve({66,57},{3,67},{3,30});curve({3,10},{20,0},{49,0});
            curve({79,0},{94,8},{98,30});break;
        default:throw runtime_error("Unexpected rank");
        }
    }
    void paint(vector<Pixel>& dst,int w,int h,Vec at,Vec size,bool small,int copies){
        const float step=160.f/w,stroke=small?5.f:2.65f;
        // Clip distance calculations to a narrow band around each edge.
        vector<float> dist(w*h,100.f);
        vector<Vec> normals(w*h);
        vector<vector<float>> rows(h);
        auto place=[&](Vec v){return at+Vec{v.x*size.x*.01f,v.y*size.y*.01f};};
        for(auto &path:paths){
            Vec a=place(path.back());
            for(Vec p:path){
                Vec b=place(p),ab=b-a;
                float length=dot(ab,ab);
                if(length<.00001f)continue;
                float top=min(a.y,b.y),bot=max(a.y,b.y);
                int x0=max(0,int((min(a.x,b.x)-9)/step)),x1=min(w,int((max(a.x,b.x)+9)/step)+1);
                int y0=max(0,int((top-9)/step)),y1=min(h,int((bot+9)/step)+1);
                for(int y=y0;y<y1;y++){
                    float py=(y+.5f)*step;
                    if(py>=top&&py<bot)rows[y].push_back(a.x+(py-a.y)*ab.x/ab.y);
                    for(int x=x0;x<x1;x++){
                        int i=y*w+x;
                        Vec rel=Vec{(x+.5f)*step,py}-a;
                        Vec off=rel-ab*clamp(dot(rel,ab)/length,0.f,1.f);
                        float d=dot(off,off);
                        if(d<dist[i]){dist[i]=d;normals[i]=unit(off);}
                    }
                }
                a=b;
            }
        }
        for(int y=0;y<h;y++){
            auto& row=rows[y];sort(row.begin(),row.end());
            size_t j=0;
            for(int x=0;x<w;x++){
                while(j<row.size() && row[j]<=(x+.5f)*step)++j;
                int i=y*w+x;
                float d=(j%2?1.f:-1.f)*sqrtf(dist[i]);
                float coverage=clamp(.5f+(d+stroke)/step,0.f,1.f);
                if(!coverage)continue;
                float fill=clamp(.5f+d/step,0.f,1.f);
                Vec n=normals[i];
                float light=-.43f*n.x+.74f*n.y;
                float bevel=small?0.f:clamp(light*max(0.f,1.f-fabsf(d)/3.3f),-.64f,.62f);
                auto &out=dst[i];
                float alpha=coverage+(1-coverage)*out[3]/255.f;
                for(int c=0;c<3;c++){
                    float body=small?(copies>1?0.f:c==1?36.f:28.f):ink[c];
                    body+=bevel>0?(255-body)*bevel:body*bevel;
                    float value=255+(body-255)*fill;
                    out[c]=u8(clamp(out[c]+(value-out[c])*coverage/alpha+.5f,0.f,255.f));
                }
                out[3]=u8(alpha*255+.5f);
            }
        }
    }
};
static vector<Pixel> rank_art(string label,int w,int h){
    bool small=label.find("SMALL_")!=string::npos;
    string name=label.substr(label.find_last_of('_')+1);
    char ch=name[0];int n=int(name.size());
    struct Box {float x,y,w,h;};
    const Box big[]={{43,40.8f,74,76},{45.6f,41,68,74.4f},{45,40.5f,69.5f,77},
        {47.5f,41,65.5f,74},{47.6f,42,62,74.5f},{45,40.6f,67.5f,77}};
    const Box mini[]={{48,50.5f,66,61.5f},{48,46,57,66},{52.5f,48,53,59},
        {48,46,57,66},{50.5f,48,52,59},{55,48,49.5f,59}};
    RankInk shape(ch);
    int slot=ch=='S'?5:ch-'A';
    Box box=(small?mini:big)[slot];
    if(n>1)box=small?(n==2?Box{21,52,109,53}:Box{5.5f,48,147,57}):
        (n==2?Box{22.5f,40,114.5f,77.5f}:Box{2.7f,40,152.5f,77.5f});
    float width=n==1?box.w:box.w/(1+.67f*(n-1));
    vector<Pixel> out(w*h);
    for(int i=n-1;i>=0;i--)shape.paint(out,w,h,{box.x+.67f*width*i,box.y},{width,box.h},small,n);
    return out;
}
