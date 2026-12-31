"""Check the physical-pixel filters with synthetic shaders and water geometry."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT / ".tools/mingw/bin/clang.exe"
VIDEO = ROOT / "ps3recomp/libs/video"


@unittest.skipUnless(os.name == "nt" and CC.is_file() and (VIDEO / "rsx_dispatch.h").is_file(),
                     "Requires the Windows kit compiler and ps3recomp headers")
class ScaleFilters(unittest.TestCase):
    def test_moments_shaders_and_projection(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / "filters.c"
            exe = src.with_suffix(".exe")
            src.write_text(FIXTURE, encoding="ascii")
            subprocess.run([CC, "-std=c11", "-O2", "-I", ROOT / "src", "-I", VIDEO,
                            "-I", ROOT / "ps3recomp/include", src, "-o", exe,
                            "-ld3dcompiler"], check=True)
            subprocess.run([exe], check=True, timeout=10)


FIXTURE = r"""
#include <windows.h>
#include <d3dcompiler.h>
#include <assert.h>
#include "hk_shadows.h"
#include "hk_waterline.h"
typedef struct {
    u32 rt_count, rt_fp16, color_mask, depth_test, depth_write, stencil_enable,
        alpha_test_enable, blend_enable, sf_rgb, df_rgb, sf_a, df_a, eq_rgb, eq_a;
} render_state_t;
#include "hk_drops_edge.h"

static void compile(const char *source) {
    ID3DBlob *code=NULL,*errors=NULL;
    HRESULT hr=D3DCompile(source,strlen(source),"test",NULL,NULL,"main","ps_5_0",0,0,&code,&errors);
    if(errors){
        fprintf(stderr,"%s\n",(char*)errors->lpVtbl->GetBufferPointer(errors));
        errors->lpVtbl->Release(errors);
    }
    assert(SUCCEEDED(hr) && code);
    code->lpVtbl->Release(code);
}

static void shadows(unsigned scale) {
    char shader[2048];
    for(unsigned axis=HK_SHADOW_X;axis<=HK_SHADOW_Y;axis++){
        int n=hk_shadow_source(shader,sizeof(shader),axis,scale);
        assert((n>0)==(scale>=1 && scale<=4));
        if(!n) continue;
        const hk_shadow_kernel k=hk_shadow_weights(axis,scale);
        assert(k.numerator<k.denominator && k.radius<=k.n);
        // Interpolated tent variance in physical pixels, checked as integers.
        unsigned variance6=(k.n*k.n-1)*k.denominator+(2*k.n+1)*k.numerator;
        assert(17*variance6==6*(axis==HK_SHADOW_X?16:36)*scale*scale*k.denominator);
        if(scale==3) compile(shader);
    }
}

static void drops(unsigned scale) {
    hk_drops_kernel k=hk_drops_weights(scale);
    const int radii[]={0,0,3,5,6,0};
    assert(k.radius==radii[scale]);
    if(!k.radius) return;
    long long sum=0,mx=0,my=0;
    for(int y=-7;y<=7;y++)for(int x=-7;x<=7;x++){
        int w=hk_drops_weight(k,x,y);
        assert(w>=0 && w==hk_drops_weight(k,-x,y) && w==hk_drops_weight(k,x,-y));
        if(abs(x)>k.radius || abs(y)>k.radius) assert(!w);
        sum+=w; mx+=w*x*x; my+=w*y*y;
    }
    assert(sum==k.norm && mx==my && 2*mx==scale*scale*sum);
}

static void waterline(unsigned scale) {
    tp_water_vertex grid[TP_WATER_TOP_N]={0};
    grid[433]=(tp_water_vertex){.p={.055f,1,-.625f},.rgba={.5f,.7f,.9f}};
    for(int i=0;i<51;i++){
        grid[459+i]=(tp_water_vertex){.p={-2.5f+.1022f*i,1,-.734375f},.rgba={0,0,0,.4f}};
        grid[510+i]=grid[459+i];
        grid[510+i].p[2]=-.84375f;
    }
    const float camera[16]={[0]=1,[5]=1,[15]=5};
    hk_waterline line;
    int valid=hk_water_project_line(&line,grid,camera,scale);
    assert(valid==(scale>=2 && scale<=4));
    if(valid){
        assert(line.scale==scale && line.x==240*scale && line.fade==.75f);
        for(int i=0;i<16;i++) assert(fabsf(line.y[i]-216*scale)<.001f);
    }
}

static void liquid_shaders(void) {
    // The hooks require specific lengths. Pad synthetic inputs with whitespace.
    const char *base="Texture2D rsx_tex[1]; SamplerState rsx_samp[1];\n"
        "cbuffer C {float4 fp_constants[26];    float4 fp_alpha;};\n"
        "struct Input {float4 position:SV_Position; float4 tc0:TEXCOORD0; float4 tc1:TEXCOORD1;};\n"
        "struct Output {float4 t0:SV_Target;}; Output main(Input input){Output _out;\n"
        "float4 _o0=input.tc0; float4 h[3]; h[2]=input.tc1; float4 cc0=input.position;\n"
        "    if (any(cc0.xyzw < 0)) discard;\n    _out.t0 = _o0;\n    return _out;}\n";
    char original[HK_EDGE_LENGTH+1],shader[HK_DROPS_CAPACITY],result[HK_DROPS_CAPACITY];
    snprintf(original,sizeof(original),"%-*s",HK_DROPS_LENGTH,base);
    assert(hk_drops_source(shader,sizeof(shader),original,3));
    assert(strstr(shader,"dw==1920 && dh==1080") && strstr(shader,"a/526684.0"));
    assert(hk_corner_source(result,sizeof(result),shader,3));
    assert(strstr(result,"wh=int2(1920,1080)") && strstr(result,"clamp(p-5,"));
    compile(result);
    snprintf(original,sizeof(original),"%-*s",HK_EDGE_LENGTH,base);
    for(unsigned scale=0;scale<=5;scale++){
        int n=hk_contact_source(shader,sizeof(shader),original,scale);
        assert((n>0)==(scale>=2 && scale<=4));
        if(scale==3){
            assert(strstr(shader,"0.20/3.0"));
            assert(hk_waterline_source(result,sizeof(result),shader));
            compile(result);
        }
    }
}

int main(void) {
    for(unsigned scale=0;scale<=5;scale++){
        shadows(scale);
        drops(scale);
        waterline(scale);
    }
    liquid_shaders();
    return 0;
}
"""
