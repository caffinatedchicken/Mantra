/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include "shield_storage.h"
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>
#include <string>
#include <cstdint>
#include <algorithm>
// Return a square thumbnail with the original image proportions.
static HBITMAP thumbnail(Gdiplus::Bitmap &src){
    unsigned w=src.GetWidth(),h=src.GetHeight();
    if(src.GetLastStatus()!=Gdiplus::Ok || !w || !h || uint64_t(w)*h>64000000)return nullptr;
    Gdiplus::Bitmap dst(256,256,PixelFormat32bppARGB);
    HBITMAP result=nullptr;
    {
        Gdiplus::Graphics g(&dst);
        g.Clear(Gdiplus::Color(255,27,25,24));
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        float scale=256.0f/std::max(w,h);
        Gdiplus::RectF rect((256-w*scale)/2,(256-h*scale)/2,w*scale,h*scale);
        if(g.DrawImage(&src,rect)!=Gdiplus::Ok)return nullptr;
    }
    dst.GetHBITMAP(Gdiplus::Color(255,27,25,24),&result);
    return result;
}
static HBITMAP read_cover(const wchar_t *sample,uint64_t offset,unsigned bytes,bool local_only){
    LocalStorageAccess access;
    if(!sample || !access.allows(sample) || (local_only && !shield_plain_local(sample)))return nullptr;
    if(bytes && bytes<=16*1024*1024){
        FILE *f=_wfopen(sample,L"rb");
        if(f){
            HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,bytes);
            void *buf=mem?GlobalLock(mem):nullptr;
            bool ok=buf && !_fseeki64(f,offset,SEEK_SET) && fread(buf,1,bytes,f)==bytes;
            fclose(f);if(buf)GlobalUnlock(mem);
            IStream *s=nullptr;
            if(ok && SUCCEEDED(CreateStreamOnHGlobal(mem,TRUE,&s))){
                HBITMAP image;
                {Gdiplus::Bitmap src(s);image=thumbnail(src);}
                s->Release();if(image)return image;
            }else if(mem)GlobalFree(mem);
        }
    }
    std::wstring folder(sample);folder.resize(folder.find_last_of(L"\\/")+1);
    for(auto base:{L"cover",L"folder",L"front"})for(auto ext:{L".jpg",L".png",L".jpeg"}){
        auto path=folder+base+ext;
        WIN32_FILE_ATTRIBUTE_DATA att;
        if(!access.allows(path) || (local_only && !shield_plain_local(path.c_str())) || !GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&att) || att.nFileSizeHigh ||
           !att.nFileSizeLow || att.nFileSizeLow>16*1024*1024)continue;
        Gdiplus::Bitmap src(path.c_str());
        if(auto image=thumbnail(src))return image;
    }
    return nullptr;
}
static HBITMAP decode_cover(const wchar_t *sample,uint64_t offset,unsigned bytes,bool local_only){
    HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token;
    HBITMAP image=nullptr;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok){
        try{image=read_cover(sample,offset,bytes,local_only);}catch(...){}
        Gdiplus::GdiplusShutdown(token);
    }
    if(SUCCEEDED(com))CoUninitialize();
    return image;
}

extern "C" HBITMAP load_cover(const wchar_t *sample,uint64_t offset,unsigned bytes){
    return decode_cover(sample,offset,bytes,false);
}
HBITMAP local_album_cover(const wchar_t *sample,uint64_t offset,unsigned bytes){
    return decode_cover(sample,offset,bytes,true);
}

#include <shlwapi.h>
HBITMAP cover_bytes(const BYTE *data,unsigned size){
    auto stream=SHCreateMemStream(data,size);if(!stream)return nullptr;
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token;HBITMAP output=nullptr;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok){
        {Gdiplus::Bitmap image(stream);output=thumbnail(image);}
        Gdiplus::GdiplusShutdown(token);
    }
    stream->Release();return output;
}
