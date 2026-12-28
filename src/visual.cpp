// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <atomic>
#include "WebView2.h"
#include "shield_web.h"
#include "visual_feed.h"
#include "temple_view.h"
static HWND window;
static HMODULE loader;
static ICoreWebView2Controller *controller;
static ICoreWebView2 *browser;
static std::atomic<bool> listening{false};
static std::atomic<bool> ambient_listening{false};
static std::atomic<bool> temple_listening{false};
static SRWLOCK lock=SRWLOCK_INIT;
static VisualFeed feed;
static unsigned serial,last;
static unsigned generation;
static RECT previous;
static bool full;
extern "C" void visual_pcm(const BYTE *data,unsigned frames,unsigned channels,unsigned bytes,unsigned rate){
    if((!listening.load(std::memory_order_relaxed) && !ambient_listening.load(std::memory_order_relaxed) && !temple_listening.load(std::memory_order_relaxed)) || !TryAcquireSRWLockExclusive(&lock))return;
    feed_pcm(&feed,data,frames,channels,bytes,rate);++serial;
    ReleaseSRWLockExclusive(&lock);
}
static void copy_feed(BYTE *out){
    unsigned at=feed.head*2;
    memcpy(out,feed.stereo+at,2048-at);
    memcpy(out+2048-at,feed.stereo,at);
}
extern "C" void ambient_capture(BOOL enable){
    if(enable && !listening.load() && !temple_listening.load()){
        AcquireSRWLockExclusive(&lock);
        memset(feed.stereo,128,sizeof(feed.stereo));
        ReleaseSRWLockExclusive(&lock);
    }
    ambient_listening.store(enable!=FALSE);
}
extern "C" BOOL ambient_snapshot(BYTE *out,unsigned *seen){
    if(!TryAcquireSRWLockShared(&lock))return FALSE;
    bool changed=*seen!=serial;
    if(changed){copy_feed(out);*seen=serial;}
    ReleaseSRWLockShared(&lock);
    return changed;
}
// A native, read-only view of the existing source feed. No extra sample
// processing, allocations or blocking calls on the playback thread.
extern "C" void temple_capture(BOOL enable){
    if(enable && !temple_listening.load() && !listening.load() && !ambient_listening.load()){
        AcquireSRWLockExclusive(&lock);
        memset(feed.stereo,128,sizeof(feed.stereo));++serial;
        ReleaseSRWLockExclusive(&lock);
    }
    temple_listening.store(enable!=FALSE);
}
extern "C" BOOL temple_snapshot(BYTE *out,unsigned *seen,unsigned *rate){
    if(!TryAcquireSRWLockShared(&lock))return FALSE;
    bool changed=*seen!=serial;
    if(changed){copy_feed(out);*seen=serial;*rate=feed.rate<44100?feed.rate:44100;}
    ReleaseSRWLockShared(&lock);
    return changed;
}
#include "visual_sandbox.h"
static std::unique_ptr<VisualSandbox> offline;
static void resize(){if(controller && window){RECT r;GetClientRect(window,&r);controller->put_Bounds(r);}}
static void send_frame(){
    if(!browser || IsIconic(window) || !TryAcquireSRWLockShared(&lock))return;
    BYTE data[2048];bool changed=last!=serial;
    if(changed){last=serial;copy_feed(data);}
    ReleaseSRWLockShared(&lock);if(!changed)return;
    wchar_t encoded[2800];DWORD len=2800;
    if(CryptBinaryToStringW(data,sizeof(data),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,encoded,&len))browser->PostWebMessageAsString(encoded);
}
static void fullscreen(){
    if(!full){GetWindowRect(window,&previous);MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
        SetWindowLongPtrW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);auto r=m.rcMonitor;
        SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
    }else{SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);SetWindowPos(window,nullptr,previous.left,previous.top,previous.right-previous.left,previous.bottom-previous.top,SWP_FRAMECHANGED|SWP_NOZORDER);}
    full=!full;
}
static void failure(){if(window){MessageBoxW(window,L"Could not open Psychedelic Mode. Check Microsoft Edge WebView2 Runtime and keep WebView2Loader.dll beside MANTRA.exe.",L"MANTRA",MB_OK);if(window)DestroyWindow(window);}}
static constexpr int page_resource=2400;
static const wchar_t *profile_folder=L"\\MANTRA\\Visualizer";
static void on_message(const wchar_t *s){
    if(!wcscmp(s,L"fullscreen") || (full && !wcscmp(s,L"exit-fullscreen")))fullscreen();
}
static void on_ready(){
    if(!ambient_listening.load() && !temple_listening.load()){
        AcquireSRWLockExclusive(&lock);memset(feed.stereo,128,2048);ReleaseSRWLockExclusive(&lock);
    }
    listening=true;
    if(!SetTimer(window,1,33,nullptr))DestroyWindow(window);
}
#include "web_panel.h"
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_CLOSE){request_web_close();return 0;}
    if(offline){
        switch(m){
        case WM_TIMER:
            if(!offline->tick(h)){
                HWND owner=GetWindow(h,GW_OWNER);
                DestroyWindow(h);
                MessageBoxW(owner,L"The isolated visualizer stopped. Network protection remains on.",L"ChickenShield",MB_OK|MB_ICONWARNING);
            }
            return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:offline->paint(h);return 0;
        case WM_MOUSEMOVE:offline->controls=GetTickCount64();return 0;
        case WM_LBUTTONDBLCLK:if(HIWORD(l)>=36)fullscreen();return 0;
        case WM_LBUTTONDOWN:
            if(GetTickCount64()-offline->controls<3300 && HIWORD(l)<36){
                if(LOWORD(l)<68)offline->select(h,1);
                else if(LOWORD(l)<178)offline->rotate=!offline->rotate;
                else if(LOWORD(l)<310)fullscreen();
            }
            offline->controls=GetTickCount64();return 0;
        case WM_KEYDOWN:
            if(w==VK_RIGHT || w==VK_LEFT || w==VK_SPACE){offline->select(h,w==VK_LEFT?-1:1);return 0;}
            if(w=='R'){offline->rotate=!offline->rotate;offline->controls=GetTickCount64();return 0;}
            break;
        }
    }
    switch(m){
    case WM_TIMER:send_frame();return 0;
    case WM_SIZE:resize();return 0;
    case WM_KEYDOWN:if(w==VK_F11 || (w==VK_ESCAPE && full)){fullscreen();return 0;}break;
    case WM_DESTROY:listening=false;++generation;window=nullptr;full=false;KillTimer(h,1);offline.reset();
        if(controller){controller->Close();controller->Release();controller=nullptr;}
        if(browser){browser->Release();browser=nullptr;}return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
extern "C" void close_visual_for_shield(){request_web_close();}
extern "C" void open_visual(HWND owner){
    if(window && close_requested)return;
    if(window){
        if(!offline && !shield_allow_web(owner))return;
        ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return;
    }
    GUID adapter{},empty{};
    ShieldRoute route=shield_route(&adapter);
    bool isolated=route==ROUTE_CLUCKIFY || (route==ROUTE_ADAPTER && !IsEqualGUID(adapter,empty));
    // Never start WebView2 after a failed sandbox launch. Ordinary mode
    // must still pass the cross-process web gate before loading the DLL.
    if(!isolated && !shield_allow_web(owner))return;
    if(isolated){
        auto worker=std::make_unique<VisualSandbox>();
        if(!worker->start()){
            auto message=std::wstring(L"Could not start the offline visualizer. WebView2 stays blocked.\n")+worker->error;
            worker.reset();
            MessageBoxW(owner,message.c_str(),L"ChickenShield",MB_OK|MB_ICONWARNING);
            return;
        }
        offline=std::move(worker);close_requested=false;
    }
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=instance;
    cls.lpszClassName=isolated?L"MantraOfflineVisual":L"MantraMilkdrop";
    cls.style=isolated?CS_DBLCLKS:0;
    cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));cls.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);RegisterClassW(&cls);
    window=CreateWindowW(cls.lpszClassName,L"MANTRA · Psychedelic Mode",WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,960,620,owner,nullptr,instance,nullptr);
    if(!window){offline.reset();return;}
    if(isolated){
        on_ready();
    }else start_web_panel();
}
