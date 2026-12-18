// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <memory>
#include <objbase.h>
#include "share_stream.h"
#include "forge_isolation.h"
#include "ambient_spectrum.h"
#include "visual_frame.h"

// Only the host opens the audio feed. A worker can return fixed-size BGRX,
// never a window message, dimensions, a filename or a command to execute.
struct VisualSandbox {
    std::wstring error;
    OfflineSandbox isolation{error,true};
    HANDLE job=nullptr,process=nullptr,handles[2]{};
    VisualFrame *page=nullptr;
    uint32_t pixels[FIELD_SIZE]{};
    float bands[AMBIENT_BANDS]{},levels[AMBIENT_BANDS]{};
    ULONGLONG updated=0,requested=0,changed=0,controls=0;
    unsigned seen=0,scene=0;
    bool rotate=false,first=true;

    ~VisualSandbox(){
        if(job)CloseHandle(job); // KILL_ON_JOB_CLOSE also covers host termination.
        if(process){WaitForSingleObject(process,2000);CloseHandle(process);}
        if(page)UnmapViewOfFile(page);
        for(auto handle:handles)if(handle)CloseHandle(handle);
    }
    bool start(){
        auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(2402),MAKEINTRESOURCEW(10));
        if(!resource || !isolation.create())return false;
        DWORD bytes=SizeofResource(nullptr,resource),written=0;
        auto code=LockResource(LoadResource(nullptr,resource));
        if(!code || !bytes)return false;
        auto exe=isolation.dir/L"MANTRA-Visual.exe";
        if(!shield_plain_local(exe.c_str()))return false;
        HANDLE file=CreateFileW(exe.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        bool saved=WriteFile(file,code,bytes,&written,nullptr) && written==bytes;
        CloseHandle(file);
        if(!saved)return false;

        job=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return false;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        handles[0]=CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,sizeof(VisualFrame),nullptr);
        handles[1]=CreateEventW(&sa,FALSE,FALSE,nullptr);
        if(!handles[0] || !handles[1])return false;
        page=(VisualFrame*)MapViewOfFile(handles[0],FILE_MAP_WRITE|FILE_MAP_READ,0,0,sizeof(VisualFrame));
        if(!page)return false;
        std::wstring cmd=L"\""+exe.wstring()+L"\"";
        for(auto h:handles)cmd+=L" "+std::to_wstring((uintptr_t)h);
        PROCESS_INFORMATION pi{};
        if(!isolation.launch(cmd,pi,job,handles))return false;
        CloseHandle(pi.hThread);process=pi.hProcess;
        for(auto h:handles)if(!SetHandleInformation(h,HANDLE_FLAG_INHERIT,0))return false;
        changed=controls=GetTickCount64();
        return true;
    }
    const wchar_t *title() const {
        static const wchar_t *names[]={L"Silk Orbit",L"Prism Bloom",L"Deep Current"};
        return names[scene];
    }
    void select(HWND h,int direction){
        scene=(scene+FIELD_SCENES+direction)%FIELD_SCENES;
        changed=controls=GetTickCount64();
        SetWindowTextW(h,(std::wstring(L"MANTRA · Psychedelic Mode · Offline · ")+title()).c_str());
    }
    bool tick(HWND h){
        if(WaitForSingleObject(process,0)!=WAIT_TIMEOUT)return false;
        if(IsIconic(h))return true;
        ULONGLONG now=GetTickCount64();
        if(requested){
            if(!InterlockedExchange((volatile LONG*)&page->ready,0))return now-requested<5000;
            memcpy(pixels,page->pixels,sizeof(pixels));
            if(first){first=false;select(h,0);}
            InvalidateRect(h,nullptr,FALSE);
        }
        if(rotate && now-changed>=30000)select(h,1);
        BYTE samples[2048];
        if(ambient_snapshot(samples,&seen)){
            ambient_analyze(samples,levels);
            updated=now;
        }
        ambient_step(bands,updated && now-updated<180?levels:nullptr);
        RECT r;GetClientRect(h,&r);
        page->input.aspect=(float)(r.right>0?r.right:1)/(r.bottom>0?r.bottom:1);
        page->input.scene=scene;
        static_assert(sizeof(bands)==sizeof(page->input.bands));
        memcpy(page->input.bands,bands,sizeof(bands));
        requested=now;
        return SetEvent(handles[1])!=FALSE;
    }
    void paint(HWND h)const{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        RECT r;GetClientRect(h,&r);
        BITMAPINFO info{};
        auto &b=info.bmiHeader;b.biSize=sizeof(b);b.biWidth=FIELD_W;b.biHeight=-FIELD_H;
        b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
        SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,0,0,r.right,r.bottom,0,0,FIELD_W,FIELD_H,pixels,&info,DIB_RGB_COLORS,SRCCOPY);
        if(GetTickCount64()-controls<3300){
            RECT bar{0,0,r.right,36};
            SetDCBrushColor(dc,RGB(14,15,28));FillRect(dc,&bar,(HBRUSH)GetStockObject(DC_BRUSH));
            auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
            SetTextColor(dc,RGB(236,238,249));SetBkMode(dc,TRANSPARENT);
            auto text=[&](int left,int right,const WCHAR *s){
                RECT box{left,0,right,36};
                DrawTextW(dc,s,-1,&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            };
            text(0,68,L"Next  ›");text(68,178,rotate?L"Rotate 30s  ✓":L"Rotate 30s");
            text(178,310,L"Fullscreen  F11");
            SetTextColor(dc,RGB(128,223,227));
            if(r.right>=445)text(r.right-135,r.right,title());
            SelectObject(dc,old);
        }
        EndPaint(h,&ps);
    }
};
