#pragma once
/* Version 1 contains raw RGBA. Version 2 uses the kit's existing libdeflate
 * with a zlib wrapper, including its Adler-32 check. Read into the final
 * upload or warm cache allocation. No filesystem writes in the player. */
typedef struct { char magic[8]; u32 w,h; } tp_art_header;
_Static_assert(sizeof(tp_art_header)==16, "Expected Windows LE 16-byte header");

static int tp_art_read_header(HANDLE file,tp_art_header *head,DWORD *stored) {
    DWORD got;
    LARGE_INTEGER length;
    if(!ReadFile(file,head,sizeof(*head),&got,NULL) || got!=sizeof(*head) ||
       !head->w || !head->h || head->w>4096 ||
       (head->h>4096 && !(head->w==1024 && head->h==8192)) ||
       !GetFileSizeEx(file,&length) || length.QuadPart<=16)return 0;
    DWORD raw=head->w*head->h*4;
    if(length.QuadPart>16+(LONGLONG)raw)return 0;
    *stored=(DWORD)(length.QuadPart-16);
    return (!memcmp(head->magic,"TPRGBA1",8) && *stored==raw) ||
           (!memcmp(head->magic,"TPRGBA2",8) && *stored<raw);
}
static int tp_art_read_pixels(HANDLE file,DWORD stored,u8 *out,DWORD raw) {
    DWORD got;
    if(stored==raw)return ReadFile(file,out,raw,&got,NULL) && got==raw;
    if(!stored || stored>raw)return 0;
    /* This code runs only on the renderer thread. Keep a single decoder
       for warmup and later texture uploads, separate from the PPU jobs. */
    typedef void* (*Alloc)(void);
    typedef int (*Decode)(void*,const void*,size_t,void*,size_t,size_t*);
    static void *state;
    static Decode decode;
    static int tried;
    if(!tried){
        tried=1;
        HMODULE lib=LoadLibraryExW(L"libdeflate.dll",NULL,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(lib){
            Alloc alloc=(Alloc)GetProcAddress(lib,"libdeflate_alloc_decompressor");
            decode=(Decode)GetProcAddress(lib,"libdeflate_zlib_decompress");
            if(alloc && decode)state=alloc();
        }
    }
    if(!state)return 0;
    u8 *data=(u8*)malloc(stored);
    size_t count=0;
    int ok=data && ReadFile(file,data,stored,&got,NULL) && got==stored &&
           !decode(state,data,stored,out,raw,&count) && count==raw;
    free(data);
    return ok;
}
