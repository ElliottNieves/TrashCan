#pragma once
/* Version 1 contains raw RGBA. Version 2 uses the kit's existing libdeflate
 * with a zlib wrapper, including its Adler-32 check. Read into the final
 * upload or warm cache allocation. No filesystem writes in the game. */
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
/* The renderer and the single manual read-ahead job must never share a
 * decompressor. The DLL is pinned by the renderer until the job has joined. */
typedef struct {
    HMODULE library;
    void *(*alloc)(void);
    void (*release)(void*);
    int (*decode)(void*,const void*,size_t,void*,size_t,size_t*);
} tp_art_codec;
static tp_art_codec tp_art_z;
static void tp_art_codec_open(void) {
    HMODULE lib=LoadLibraryExW(L"libdeflate.dll",NULL,
        LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(lib){
        tp_art_z.library=lib;
        tp_art_z.alloc=(void*(*)(void))GetProcAddress(lib,"libdeflate_alloc_decompressor");
        tp_art_z.release=(void(*)(void*))GetProcAddress(lib,"libdeflate_free_decompressor");
        tp_art_z.decode=(int(*)(void*,const void*,size_t,void*,size_t,size_t*))
            GetProcAddress(lib,"libdeflate_zlib_decompress");
    }
}
static void tp_art_codec_close(void) {
    if(tp_art_z.library)FreeLibrary(tp_art_z.library);
    memset(&tp_art_z,0,sizeof(tp_art_z));
}
static int tp_art_read_pixels(HANDLE file,DWORD stored,u8 *out,DWORD raw) {
    DWORD got;
    if(stored==raw)return ReadFile(file,out,raw,&got,NULL) && got==raw;
    if(!stored || stored>raw)return 0;
    if(!tp_art_z.alloc || !tp_art_z.decode || !tp_art_z.release)return 0;
    void *state=tp_art_z.alloc();
    if(!state)return 0;
    u8 *data=(u8*)malloc(stored);
    size_t count=0;
    int ok=data && ReadFile(file,data,stored,&got,NULL) && got==stored &&
           !tp_art_z.decode(state,data,stored,out,raw,&count) && count==raw;
    free(data);
    tp_art_z.release(state);
    return ok;
}

/* Prompts that miss the warm cache and manual read-ahead both need a
 * complete image of known dimensions, in either supported pack format. */
static int tp_art_load_exact(const wchar_t *path,u8 *out,u32 w,u32 h){
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                         FILE_FLAG_SEQUENTIAL_SCAN,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    DWORD stored;
    tp_art_header head;
    int ok=tp_art_read_header(f,&head,&stored) && head.w==w && head.h==h &&
           tp_art_read_pixels(f,stored,out,w*h*4);
    CloseHandle(f);
    return ok;
}
