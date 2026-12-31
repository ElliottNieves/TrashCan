#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cwchar>
#include <new>

// Load only the packaged raw DEFLATE decoder next to the game executable.
// Each submitting thread owns a decoder. Preserve synchronous dispatch,
// size checks, local staging and guest signal order, even on fallback.
namespace {
struct EdgeDecoder {
    using Alloc = void*(*)();
    using Free = void(*)(void*);
    using Decode = int(*)(void*,const void*,size_t,void*,size_t,size_t*);
    HMODULE dll=nullptr;
    void* state=nullptr;
    Alloc alloc=nullptr;
    Free release=nullptr;
    Decode decode=nullptr;
    bool check=false;
    unsigned verified=0;
    EdgeDecoder(){
        if(std::getenv("TP_REFERENCE_INFLATE"))return;
        wchar_t path[2048];
        DWORD n=GetModuleFileNameW(nullptr,path,2048);
        if(!n || n>=2000)return;
        auto name=std::wcsrchr(path,L'\\');
        if(!name)return;
        std::wcscpy(name+1,L"libdeflate.dll");
        dll=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
        if(!dll)return;
        alloc=(Alloc)GetProcAddress(dll,"libdeflate_alloc_decompressor");
        release=(Free)GetProcAddress(dll,"libdeflate_free_decompressor");
        decode=(Decode)GetProcAddress(dll,"libdeflate_deflate_decompress");
        if(alloc && release && decode)state=alloc();
        check=std::getenv("TP_CHECK_INFLATE")!=nullptr;
        if(state)std::fprintf(stderr,"[edge-decode] libdeflate ready, compare=%d\n",int(check));
    }
    ~EdgeDecoder(){if(state)release(state);if(dll)FreeLibrary(dll);}
    int run(char* out,int size,const char* input,int n){
        size_t written=0;
        if(!state || decode(state,input,n,out,size,&written)!=0 || written!=size_t(size))
            return stbi_zlib_decode_noheader_buffer(out,size,input,n);
        verify(out,size,input,n);
        return size;
    }
    void verify(const char* out,int size,const char* input,int n){
        if(check){
            thread_local char reference[65536];
            int count=stbi_zlib_decode_noheader_buffer(reference,size,input,n);
            if(count!=size || std::memcmp(reference,out,size)!=0){
                std::fprintf(stderr,"[edge-decode] mismatch at segment %u\n",verified+1);
                std::abort();
            }
            ++verified;
            if(!(verified & (verified-1)))std::fprintf(stderr,"[edge-decode] checked=%u\n",verified);
        }
    }
};
#include "edge_batch.inc"
}
