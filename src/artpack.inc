/* Renderer thread only. Optional local texture inventory and exact overrides.
 * TP_ART_DUMP and TP_ART_PACK are independent directory names. Supply a
 * subset of exported names in the pack. Restart to change the pack.
 * File = TPRGBA1 (raw) or TPRGBA2 (zlib), LE32 width, LE32 height, top-down
 * straight RGBA8 in shader-visible component order. No colour conversion.
 * These files contain private game data and belong in an ignored folder. */
#include <bcrypt.h>
#include <wchar.h>

enum { TP_ART_RECORDS = 2048, TP_ART_DUMP_COUNT = 512,
       TP_ART_DUMP_BYTES = 128u << 20, TP_ART_CACHE_BYTES = 64u << 20 };
typedef struct {
    char id[65];
    u8 *pixels;
    u8 *base;
    ID3D12Resource *staged;
    u32 w,h,loaded,dumped,seen;
} tp_art_item;
static struct {
    int enabled;
    int timing,catalog;
    wchar_t dump[MAX_PATH], pack[MAX_PATH], prompts[MAX_PATH];
    BCRYPT_ALG_HANDLE alg;
    u32 dumped, bytes, cached, replaced, rejected, count;
    u32 splash_count;
    tp_art_item *cards[27],*manual_first[2],*boot_first[2];
    tp_art_item *outlamp,*gameover;
    u32 next_card,next_title,staged_bytes,staging,page_stage;
    char splash[64][65];
    tp_art_item item[TP_ART_RECORDS];
} tp_art;

#include "art_storage.h"

static void tp_art_directory(wchar_t *out,const wchar_t *name,int create) {
    wchar_t path[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(name,path,MAX_PATH);
    if (!n || n>=MAX_PATH) return;
    n=GetFullPathNameW(path,MAX_PATH,out,NULL);
    if (!n || n+74>=MAX_PATH) { out[0]=0; return; }
    if (create) CreateDirectoryW(out,NULL);
    DWORD attr=GetFileAttributesW(out);
    if (attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_DIRECTORY)) {
        fprintf(stderr,"[tp-art] unavailable %s directory\n",create?"dump":"pack");
        out[0]=0;
    }
}
static void tp_art_prime(void);
static void tp_manual_close(void);
static void tp_page_close(void);
#include "art_start.inc"
#include "art_release.h"
static void tp_art_init(HANDLE *reader) {
    tp_art_directory(tp_art.pack,L"TP_ART_PACK",0);
    tp_art_directory(tp_art.dump,L"TP_ART_DUMP",1);
    tp_art_directory(tp_art.prompts,L"TP_PROMPTS",0);
    if (!tp_art.pack[0] && !tp_art.dump[0] && !tp_art.prompts[0]) return;
    if (tp_art.pack[0] && !_wcsicmp(tp_art.pack,tp_art.dump)) {
        fprintf(stderr,"[tp-art] same pack and dump directory, disabling dump\n");
        tp_art.dump[0]=0;
    }
    if (BCryptOpenAlgorithmProvider(&tp_art.alg,BCRYPT_SHA256_ALGORITHM,NULL,0)<0) {
        fprintf(stderr,"[tp-art] SHA-256 unavailable, keeping original assets\n");
        return;
    }
    tp_art.enabled=1;
    if(tp_art.pack[0])tp_art_codec_open();
    tp_art.timing=getenv("TP_ART_TIME")!=NULL;
    if(tp_art.pack[0] && getenv("TP_ART_PRIME")){
        tp_art.staging=!getenv("TP_NO_MENU_STAGE");
        tp_art.page_stage=tp_art.staging && !getenv("TP_NO_PAGE_STAGE");
        tp_art_read_startup(reader);
    }
    fprintf(stderr,"[tp-art] enabled dump=%d pack=%d\n",!!tp_art.dump[0],!!tp_art.pack[0]);
}
static void tp_art_close(void) {
    tp_drain_splashes();
    tp_page_close();
    tp_manual_close();
    tp_art_codec_close();
    if (tp_art.enabled)
        fprintf(stderr,"[tp-art] unique=%u dumped=%u bytes=%u replaced=%u rejected=%u\n",
                tp_art.count,tp_art.dumped,tp_art.bytes,tp_art.replaced,tp_art.rejected);
    if (tp_art.alg) BCryptCloseAlgorithmProvider(tp_art.alg,0);
    for (unsigned i=0;i<TP_ART_RECORDS;i++) {
        ID3D12Resource *staged=tp_art.item[i].staged;
        if(staged)staged->lpVtbl->Release(staged);
        free(tp_art.item[i].pixels);
        free(tp_art.item[i].base);
    }
    memset(&tp_art,0,sizeof(tp_art));
}
static int tp_art_overlap(const rsx_dsp_texture *t,u32 span,u32 loc,u32 off,u64 size) {
    return loc==t->location && t->offset<off+size && off<(u64)t->offset+span;
}
static int tp_art_static(const rsx_dsp_texture *t,u32 span) {
    /* Screen-aligned aliases can be subrectangles. Reject overlaps with
     * live colour, depth or display storage, not just exact offsets. */
    for (u32 i=0;i<g.n_surfaces;i++) {
        const surface_t *s=&g.surfaces[i];
        u32 row=s->pitch?s->pitch:s->w*8;
        if (s->tex && tp_art_overlap(t,span,s->location,s->offset,(u64)row*s->h)) return 0;
    }
    for (u32 i=0;i<g.n_zdepths;i++) {
        const zdepth_t *s=&g.zdepths[i];
        if (s->tex && tp_art_overlap(t,span,s->location,s->offset,(u64)s->w*s->h*4)) return 0;
    }
    for (u32 i=0;i<8;i++) {
        const display_buffer_t *d=&g.display_buffers[i];
        if (d->valid && tp_art_overlap(t,span,d->location,d->offset,
                (u64)(d->pitch?d->pitch:d->width*4)*d->height)) return 0;
    }
    /* Shared simulation grids, loading atlas and rotating text surfaces.
     * The item-label pair can move when the next stage is loaded. */
    if (tp_art_overlap(t,span,1,0x02608400,3u*256*256*8) ||
        tp_art_overlap(t,span,1,0x06725800,512u*512*4)) return 0;
    if (t->location==1 && (t->format&255)==0xa5 && t->width==256 && t->height==32) return 0;
    return 1;
}
static tp_art_item *tp_art_find(const char id[65],u32 bucket){
    for (u32 i=0;i<TP_ART_RECORDS;i++) {
        tp_art_item *item=&tp_art.item[(bucket+i)%TP_ART_RECORDS];
        if (!item->id[0] || !memcmp(item->id,id,65))return item;
    }
    return NULL;
}
static tp_art_item *tp_art_key(const rsx_dsp_texture *t,u32 remap,const u8 *src,u32 span,u32 mips) {
    /* TPA1 + LE32 fields, then every original source byte including all
     * levels and padding. Never depend on allocator addresses or slots. */
    u32 desc[8]={0x31415054u,t->width,t->height,t->format&255u,remap,mips,
                 (t->format&TEX_FMT_LINEAR)?t->pitch:0,span};
    BCRYPT_HASH_HANDLE hash=NULL;
    u8 digest[32];
    int ok=BCryptCreateHash(tp_art.alg,&hash,NULL,0,NULL,0,0)>=0 &&
           BCryptHashData(hash,(PUCHAR)desc,sizeof(desc),0)>=0 &&
           BCryptHashData(hash,(PUCHAR)src,span,0)>=0 &&
           BCryptFinishHash(hash,digest,sizeof(digest),0)>=0;
    if (hash) BCryptDestroyHash(hash);
    if (!ok) return NULL;
    static const char hex[]="0123456789abcdef";
    char id[65];
    for (u32 i=0;i<32;i++) {
        id[2*i]=hex[digest[i]>>4];
        id[2*i+1]=hex[digest[i]&15];
    }
    id[64]=0;
    u32 bucket=digest[0]+256u*digest[1];
    tp_art_item *item=tp_art_find(id,bucket);
    if(item && !item->id[0])memcpy(item->id,id,65);
    if(item && !item->seen){
        item->seen=1;
        tp_art.count++;
    }
    return item;
}

#include "ui_bc.h"
static void tp_art_path(wchar_t out[MAX_PATH],const wchar_t *dir,const char *id) {
    size_t n=wcslen(dir);
    memcpy(out,dir,n*sizeof(*out));
    out[n++]=L'\\';
    for (unsigned i=0;i<64;i++) out[n++]=(wchar_t)id[i];
    memcpy(out+n,L".tprgba",sizeof(L".tprgba"));
}
#include "manual_pages.inc"
#include "art_residency.inc"
#include "menu_art.inc"
#include "page_stage.inc"
#include "art_prime.inc"
static void tp_art_dump(tp_art_item *item,const rsx_dsp_texture *t,u32 fmt,u32 remap,
                        const u8 *src,u32 texel,u32 block) {
    const u32 w=t->width,h=t->height,bytes=w*h*4;
    if (item->dumped || tp_art.dumped>=TP_ART_DUMP_COUNT ||
        bytes>TP_ART_DUMP_BYTES-tp_art.bytes) return;
    item->dumped=1;
    wchar_t path[MAX_PATH];
    tp_art_path(path,tp_art.dump,item->id);
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        if (GetLastError()!=ERROR_FILE_EXISTS)
            fprintf(stderr,"[tp-art] cannot create dump id=%s err=%lu\n",item->id,GetLastError());
        return;
    }
    u8 *rgba=(u8*)malloc(bytes);
    if (rgba && block) {
        for (u32 y=0;y<h;y+=4) for (u32 x=0;x<w;x+=4)
            tp_art_bc(src+((y/4)*(w/4)+x/4)*block,fmt,remap,rgba+(y*w+x)*4,w*4);
    } else if (rgba) {
        const int linear=(t->format&TEX_FMT_LINEAR)!=0;
        const u32 pitch=t->pitch?t->pitch:w*texel;
        const u32 lw=log2_u32(w),lh=log2_u32(h);
        for (u32 y=0;y<h;y++) for (u32 x=0;x<w;x++) {
            const u8 *p=src+(linear?y*pitch+x*texel:morton_index(x,y,lw,lh)*texel);
            decode_texel(fmt,p,remap,rgba+(y*w+x)*4);
        }
    }
    const tp_art_header hdr={"TPRGBA1",w,h};
    DWORD n=0;
    int ok=rgba && WriteFile(file,&hdr,sizeof(hdr),&n,NULL) && n==sizeof(hdr) &&
            WriteFile(file,rgba,bytes,&n,NULL) && n==bytes;
    free(rgba);
    CloseHandle(file);
    if (!ok) {
        DeleteFileW(path); /* only the incomplete file we just created */
        fprintf(stderr,"[tp-art] dump failed id=%s\n",item->id);
        return;
    }
    tp_art.dumped++;
    tp_art.bytes+=bytes;
    fprintf(stderr,"[tp-art] dump id=%s frame=%u src=%u:%08x %ux%u fmt=%02x remap=%04x\n",
            item->id,g_ld_frames,t->location,t->offset,w,h,t->format&255,remap);
}

/* A mipmapped source keeps its range, plus one level per doubling. Single
 * level UI retains a single level. Compute the complete footprint first:
 * create_texture_mipped itself can stop midway when uploads are full. */
static u32 tp_art_levels(tex_level_t levels[14],u32 w,u32 h,u32 mips,u32 scale,
                         u32 *count,u64 *end) {
    u32 bytes=0;
    if (mips>1) mips+=scale==4?2:scale==2?1:0;
    *count=0;
    *end=g.upload_used;
    for (u32 i=0;i<mips && i<14;i++) {
        levels[i]=(tex_level_t){w,h,NULL,w*4,h};
        *end=((*end+511u)&~511ull)+(u64)((w*4+255u)&~255u)*h;
        bytes+=w*h*4;
        ++*count;
        if (w==1 && h==1) break;
        if (w>1) w>>=1;
        if (h>1) h>>=1;
    }
    return bytes;
}
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
/* Eight 16-bit samples per row. PMADDWD combines each horizontal pair. */
static inline __m128i tp_art_channel(__m128i low,__m128i high,unsigned shift) {
    const __m128i mask=_mm_set1_epi32(255);
    return _mm_packs_epi32(_mm_and_si128(_mm_srli_epi32(low,shift),mask),
                           _mm_and_si128(_mm_srli_epi32(high,shift),mask));
}
static inline __m128i tp_art_colour(__m128i top,__m128i bot,__m128i a,__m128i b,
                                   __m128 bias,__m128 inv) {
    __m128i sum=_mm_add_epi32(_mm_madd_epi16(top,a),_mm_madd_epi16(bot,b));
    return _mm_cvttps_epi32(_mm_mul_ps(_mm_add_ps(_mm_cvtepi32_ps(sum),bias),inv));
}
#endif
static void tp_art_reduce(const tex_level_t *prev,u8 *dst,u32 w,u32 h) {
    /* Alpha-weighted colour avoids dark edges around transparent glyphs. */
    for (u32 y=0;y<h;y++) {
        const u8 *row=prev->data+2*y*prev->row_bytes;
        const u32 stride=prev->h>1?prev->row_bytes:0;
        u32 x=0;
#if defined(__SSE2__) || defined(_M_X64)
        for(;x+4<=w;x+=4,dst+=16) {
            const u8 *p=row+x*8;
            __m128i t0=_mm_loadu_si128((const __m128i*)p);
            __m128i t1=_mm_loadu_si128((const __m128i*)(p+16));
            __m128i b0=_mm_loadu_si128((const __m128i*)(p+stride));
            __m128i b1=_mm_loadu_si128((const __m128i*)(p+stride+16));
            __m128i a=tp_art_channel(t0,t1,24),b=tp_art_channel(b0,b1,24);
            __m128i alpha=_mm_madd_epi16(_mm_add_epi16(a,b),_mm_set1_epi16(1));
            if(_mm_movemask_epi8(_mm_cmpeq_epi32(alpha,_mm_setzero_si128()))==0xffff){
                _mm_storeu_si128((__m128i*)dst,_mm_setzero_si128());
                continue;
            }
            if(_mm_movemask_epi8(_mm_cmpeq_epi32(alpha,_mm_set1_epi32(1020)))==0xffff){
                __m128i out=_mm_set1_epi32(0xff000000);
                for(unsigned shift=0;shift<24;shift+=8) {
                    __m128i sum=_mm_add_epi16(tp_art_channel(t0,t1,shift),tp_art_channel(b0,b1,shift));
                    sum=_mm_madd_epi16(sum,_mm_set1_epi16(1));
                    __m128i avg=_mm_srli_epi32(_mm_add_epi32(sum,_mm_set1_epi32(2)),2);
                    out=_mm_or_si128(out,_mm_slli_epi32(avg,shift));
                }
                _mm_storeu_si128((__m128i*)dst,out);
                continue;
            }
            __m128 weight=_mm_cvtepi32_ps(alpha);
            __m128 inv=_mm_div_ps(_mm_set1_ps(1.f),_mm_max_ps(weight,_mm_set1_ps(1.f)));
            /* Move away from integer boundaries before truncation. Even and
               odd weights leave >= 0.25/1020 margin, above the worst float
               error (2*256*2^-23). Zero weight still truncates to zero. */
            __m128 bias=_mm_add_ps(_mm_mul_ps(weight,_mm_set1_ps(.5f)),_mm_set1_ps(.25f));
            __m128i out=_mm_slli_epi32(_mm_srli_epi32(_mm_add_epi32(alpha,_mm_set1_epi32(2)),2),24);
            for(unsigned shift=0;shift<24;shift+=8) {
                __m128i v=tp_art_colour(tp_art_channel(t0,t1,shift),tp_art_channel(b0,b1,shift),
                                        a,b,bias,inv);
                out=_mm_or_si128(out,_mm_slli_epi32(v,shift));
            }
            _mm_storeu_si128((__m128i*)dst,out);
        }
#endif
        for (;x<w;x++) {
            const u8 *a=row+8*x;
            const u8 *b=a+(prev->w>1?4:0);
            const u8 *c=a+stride;
            const u8 *d=c+(prev->w>1?4:0);
            unsigned alpha=a[3]+b[3]+c[3]+d[3];
            for (unsigned i=0;i<3;i++) {
                unsigned v=a[i]*a[3]+b[i]*b[3]+c[i]*c[3]+d[i]*d[3];
                dst[i]=(u8)(alpha?(v+alpha/2)/alpha:0);
            }
            dst[3]=(u8)((alpha+2)/4);
            dst+=4;
        }
    }
}
/* Several 4096-square screens can arrive in the same list. A failed
 * replacement would otherwise cache the low-res original for the scene.
 * Keep 64 MiB in the normal ring for later draws. Use a temporary upload
 * only on demand and release it at the list's existing completion fence. */
static ID3D12Resource *tp_art_upload(const tex_level_t *levels,u32 count,u64 end) {
    if(end<=UPLOAD_SIZE && (!tp_art.pack[0] || end+(64u<<20)<=UPLOAD_SIZE))
        return create_texture_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,levels,count);
    return tp_extra_upload(DXGI_FORMAT_R8G8B8A8_UNORM,levels,count,0,0,tp_upload_bytes(levels,count));
}
static ID3D12Resource *tp_extra_upload(DXGI_FORMAT format,const tex_level_t *levels,u32 count,
                                       u32 source_pitch,u32 remap,u64 bytes){
    if(!bytes || bytes>UPLOAD_SIZE || g.n_retired_textures>=MAX_RETIRED_TEXTURES)
        return NULL; /* retire_texture must never flush in the middle of a draw */
    static u64 frame;
    static u32 extra;
    if(frame!=g_ld_frames){frame=g_ld_frames;extra=0;}
    const u32 aligned=((u32)bytes+65535u)&~65535u;
    if(aligned>(128u<<20)-extra)return NULL;
    D3D12_HEAP_PROPERTIES heap={0};
    heap.Type=D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc={0};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=aligned;
    desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource *stage=NULL;
    if(FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&heap,D3D12_HEAP_FLAG_NONE,
            &desc,D3D12_RESOURCE_STATE_GENERIC_READ,NULL,&IID_ID3D12Resource,(void**)&stage)))
        return NULL;
    D3D12_RANGE empty={0,0};
    u8 *mapped=NULL;
    if(FAILED(stage->lpVtbl->Map(stage,0,&empty,(void**)&mapped))){
        stage->lpVtbl->Release(stage);
        return NULL;
    }
    /* This synchronous renderer-thread helper records copies only. The
     * relative mip offsets are unchanged because both starts are aligned. */
    ID3D12Resource *ring=g.upload;
    u8 *base=g.upload_mapped;
    const u32 used=g.upload_used;
    g.upload=stage; g.upload_mapped=mapped; g.upload_used=0;
    ID3D12Resource *result=tp_record_mipped(format,levels,count,source_pitch,remap);
    g.upload=ring; g.upload_mapped=base; g.upload_used=used;
    stage->lpVtbl->Unmap(stage,0,NULL);
    if(!result){stage->lpVtbl->Release(stage);return NULL;}
    extra+=aligned;
    retire_texture(stage);
    if(tp_art.timing)fprintf(stderr,"[tp-art] temporary upload bytes=%u frame=%u\n",aligned,g_ld_frames);
    return result;
}
static ID3D12Resource *tp_art_replace(tp_art_item *item,const rsx_dsp_texture *t,u32 mips) {
    if (item->loaded==2) return NULL; /* negative cache for this run */
    LARGE_INTEGER start={0},header={0},input={0},prepared={0},done={0};
    if(tp_art.timing)QueryPerformanceCounter(&start);
    tp_manual_take(item);
    tp_art_header head={"TPRGBA1",item->w,item->h};
    HANDLE file=INVALID_HANDLE_VALUE;
    DWORD stored=0;
    u8 *data=item->pixels;
    if (!data && !item->base) {
        wchar_t path[MAX_PATH];
        tp_art_path(path,tp_art.pack,item->id);
        file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        if (file==INVALID_HANDLE_VALUE) {
            item->loaded=2;
            if (GetLastError()!=ERROR_FILE_NOT_FOUND)
                fprintf(stderr,"[tp-art] unreadable id=%s err=%lu\n",item->id,GetLastError());
            return NULL;
        }
        if(!tp_art_read_header(file,&head,&stored) ||
           (head.h>4096 && !(t->width==512 && t->height==4096)))goto invalid;
    }
    if(tp_art.timing)QueryPerformanceCounter(&header);
    const u32 scale=head.w/t->width;
    if ((scale!=1 && scale!=2 && scale!=4) || head.w!=scale*t->width || head.h!=scale*t->height)
        goto invalid;
    tex_level_t levels[14];
    u32 count;
    u64 end;
    const u32 bytes=tp_art_levels(levels,head.w,head.h,mips,scale,&count,&end);
    if (!data && item->base){
        if(count==1)data=item->base;
        else {
            data=(u8*)malloc(bytes);
            if(!data)return NULL;
            memcpy(data,item->base,head.w*head.h*4);
        }
    }
    if (!data) {
        DWORD base=head.w*head.h*4;
        data=(u8*)malloc(bytes);
        if (!data || !tp_art_read_pixels(file,stored,data,base)) {
            free(data);
            goto invalid;
        }
        CloseHandle(file);
        file=INVALID_HANDLE_VALUE;
        item->w=head.w; item->h=head.h;
        item->loaded=1;
    }
    if(tp_art.timing)QueryPerformanceCounter(&input);
    u8 *ptr=data;
    for (u32 i=0;i<count;i++) {
        if (i && !item->pixels) tp_art_reduce(&levels[i-1],ptr,levels[i].w,levels[i].h);
        levels[i].data=ptr;
        ptr+=levels[i].row_bytes*levels[i].h;
    }
    if (!item->pixels && data!=item->base && bytes<=TP_ART_CACHE_BYTES-tp_art.cached) {
        item->pixels=data;
        tp_art.cached+=bytes;
    }
    if(tp_art.timing)QueryPerformanceCounter(&prepared);
    ID3D12Resource *tex=NULL;
    if(count==1 && item->w==4096 && item->h==4096)
        tex=tp_page_finish(item->id,data);
    if(!tex && count==1 && item->staged){
        tex=item->staged;
        item->staged=NULL; /* ownership passes to the ordinary texture cache */
        tp_art.staged_bytes-=item->w*item->h*4;
        if(tp_art.timing)fprintf(stderr,"[tp-menu-use] frame=%u id=%.12s\n",g_ld_frames,item->id);
    }else if(!tex)tex=tp_art_upload(levels,count,end);
    if(tex && count==1 && tp_art_residency_kind(item,mips)==TP_ART_SPLASH){
        u8 *cached=item->pixels,*base=item->base;
        if(cached)tp_art.cached-=bytes;
        item->pixels=NULL;
        item->base=NULL;
        if(data!=base && data!=cached)tp_drop_splash(data);
        if(cached!=base)tp_drop_splash(cached);
        tp_drop_splash(base);
    }else if(!(tex && count==1 && tp_manual_after_upload(item,data)) &&
             data!=item->pixels && data!=item->base){
        free(data);
    }
    if(tp_art.timing){
        LARGE_INTEGER hz;QueryPerformanceCounter(&done);QueryPerformanceFrequency(&hz);
        double us=1000000./hz.QuadPart;
        fprintf(stderr,"[tp-art-time] %.12s frame=%u header=%.1f read=%.1f mip=%.1f gpu=%.1f total=%.1f us\n",
            item->id,g_ld_frames,us*(header.QuadPart-start.QuadPart),us*(input.QuadPart-header.QuadPart),
            us*(prepared.QuadPart-input.QuadPart),us*(done.QuadPart-prepared.QuadPart),us*(done.QuadPart-start.QuadPart));
    }
    if (tex) {
        ++tp_art.replaced;
        fprintf(stderr,"[tp-art] replaced id=%s frame=%u src=%u:%08x %ux%u -> %ux%u mips=%u\n",
                item->id,g_ld_frames,t->location,t->offset,t->width,t->height,head.w,head.h,count);
    } else fprintf(stderr,"[tp-art] upload failed id=%s\n",item->id);
    return tex;
invalid:
    if (file!=INVALID_HANDLE_VALUE) CloseHandle(file);
    ++tp_art.rejected;
    item->loaded=2;
    fprintf(stderr,"[tp-art] invalid replacement id=%s expected=%ux%u scale=1,2,4\n",
            item->id,t->width,t->height);
    return NULL;
}

extern u8 *tp_display_mask(const u8*,unsigned,unsigned,unsigned,int*);
static ID3D12Resource *tp_art_caption(const rsx_dsp_texture *t,u32 remap,const u8 *snapshot){
    if(!tp_art.pack[0] || !snapshot || t->dimension!=2 || t->location!=1 ||
       t->cubemap || (t->format&255)!=0xa5 || t->mipmaps>1)return NULL;
    const unsigned w=t->width,h=t->height;
    if(!w||!h||w>1024||h>512||w*h>131072)return NULL;
    unsigned pitch=t->pitch?t->pitch:w*4;
    if(pitch<w*4 || pitch>16384 || texture_source_span(t)<pitch*(h-1)+w*4)return NULL;
    u64 bytes=(u64)w*h*16*4;
    u64 end=(((u64)g.upload_used+511)&~511ull)+(u64)((16*w+255)&~255u)*4*h;
    int white=0;
    u8 *mask=tp_display_mask(snapshot,w,h,pitch,&white);
    if(!mask)return NULL;
    u8 *dest=(u8*)malloc((size_t)bytes);
    if(!dest){free(mask);return NULL;}
    /* Every channel comes from one byte of coverage. Decode the palette
       once with the real RSX remap, including constants and swizzles. */
    u32 colour[256];
    for(unsigned i=0;i<256;i++){
        u8 c=white?255:(u8)i;
        const u8 guest[4]={(u8)i,c,c,c};
        decode_texel(TEX_FMT_A8R8G8B8,guest,remap,(u8*)&colour[i]);
    }
    for(unsigned i=0;i<16*w*h;i++)((u32*)dest)[i]=colour[mask[i]];
    tex_level_t level={4*w,4*h,dest,16*w,4*h};
    ID3D12Resource *result=tp_art_upload(&level,1,end);
    static unsigned reports;
    if(result && reports++<6)fprintf(stderr,"[tp-caption] matched %ux%u -> %ux%u\n",w,h,w*4,h*4);
    free(mask);free(dest);
    return result;
}
#include "prompt_art.inc"
static ID3D12Resource *tp_art_texture(const rsx_dsp_texture *t,u32 remap,
                                     const u8 *snapshot,u64 original_hash,u32 *tag,u32 *kind) {
    *tag=0;
    if(!tp_art.pack[0] && !tp_art.dump[0] && !tp_prompt_size(t))return NULL;
    if((t->format&255)==0xa5){
        ID3D12Resource *caption=tp_art_caption(t,remap,snapshot);
        if(caption)return caption;
    }
    if (!tp_art.pack[0] && (tp_art.dumped>=TP_ART_DUMP_COUNT ||
        tp_art.bytes>=TP_ART_DUMP_BYTES)) return NULL;
    const u32 w=t->width,h=t->height;
    if(!tp_art.dump[0] && !tp_prompt_size(t) &&
       !tp_catalog_possible(w,h,t->format&255,remap))return NULL;
    // The staff roll is four isolated, vertically scrolling BC2 strips.
    // Permit their specific tall layout without widening general overrides.
    const int credit_strip=w==512 && h==4096 && (t->format&TEX_FMT_BASE_MASK)==TEX_FMT_DXT23;
    if (t->dimension!=2 || t->cubemap || !w || !h || w>2048 || (h>2048 && !credit_strip) ||
        t->location>1 || (t->format&TEX_FMT_UNNORM)) return NULL;
    const u32 fmt=t->format&TEX_FMT_BASE_MASK;
    const int linear=(t->format&TEX_FMT_LINEAR)!=0;
    u32 texel=0,block=0;
    switch (fmt) {
        case TEX_FMT_DXT1: block=8; break;
        case TEX_FMT_DXT23:
        case TEX_FMT_DXT45: block=16; break;
        case TEX_FMT_A8R8G8B8: texel=4; break;
        case TEX_FMT_A1R5G5B5:
        case TEX_FMT_A4R4G4B4:
        case TEX_FMT_G8B8:
        case TEX_FMT_R5G6B5: texel=2; break;
        case TEX_FMT_B8:
            if (linear) return NULL; /* movie planes */
            texel=1; break;
        default: return NULL;
    }
    if (block && ((w|h)&3)) return NULL; /* padded GPU dimensions */
    if (!block && !linear && ((w&(w-1)) || (h&(h-1)))) return NULL;
    if (!block && linear && t->pitch && (t->pitch<w*texel || t->pitch>16384)) return NULL;
    const u32 span=texture_source_span(t);
    if (!span || span>(32u<<20) || !tp_art_static(t,span)) return NULL;
    u32 mips=linear || !t->mipmaps?1:t->mipmaps;
    if (mips>14) mips=14;

    /* The normal cache already has exact owned bytes in most cases.
     * For tiny textures or snapshot exhaustion, verify a private copy
     * against both the current guest bytes and the original cache hash. */
    u8 *owned=NULL;
    if (!snapshot) {
        const u8 *src=guest_ptr(t->location,t->offset,span);
        if (!src || !(owned=(u8*)malloc(span))) return NULL;
        memcpy(owned,src,span);
        if (memcmp(owned,src,span) || tp_source_hash(owned,span)!=original_hash) {
            free(owned);
            return NULL;
        }
        snapshot=owned;
    }
    tp_art_item *item=tp_art_key(t,remap,snapshot,span,mips);
    if (item && tp_art.dump[0]) tp_art_dump(item,t,fmt,remap,snapshot,texel,block);
    ID3D12Resource *custom=NULL;
    if(item && tp_prompt_size(t)){
        *tag=tp_prompt_tag(item->id);
        if((*tag>>24)>16 && (*tag&0xffffff))custom=tp_prompt_strip((*tag>>24)-1,item,t,snapshot,block,fmt,remap,mips);
        else if((*tag>>24)<=16 && (*tag&255))custom=tp_prompt_upload(*tag&255,item,t,snapshot,block,fmt,remap,mips);
    }
    free(owned);
    if(custom)return custom;
    if(!item || !tp_art.pack[0])return NULL;
    custom=tp_art_replace(item,t,mips);
    if(custom && kind && !*tag)*kind=tp_art_residency_kind(item,mips);
    return custom;
}
