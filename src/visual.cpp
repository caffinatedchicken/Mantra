// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <atomic>
#include "WebView2.h"
#include "visual_feed.h"
static HWND window;
static HMODULE loader;
static ICoreWebView2Controller *controller;
static ICoreWebView2 *browser;
static std::atomic<bool> listening{false};
static SRWLOCK lock=SRWLOCK_INIT;
static VisualFeed feed;
static unsigned serial,last;
static unsigned generation;
static RECT previous;
static bool full;
extern "C" void visual_pcm(const BYTE *data,unsigned frames,unsigned channels,unsigned bytes,unsigned rate){
    if(!listening.load(std::memory_order_relaxed) || !TryAcquireSRWLockExclusive(&lock))return;
    feed_pcm(&feed,data,frames,channels,bytes,rate);++serial;
    ReleaseSRWLockExclusive(&lock);
}
static void resize(){if(controller && window){RECT r;GetClientRect(window,&r);controller->put_Bounds(r);}}
static void send_frame(){
    if(!browser || IsIconic(window) || !TryAcquireSRWLockShared(&lock))return;
    BYTE data[2048];unsigned at=feed.head*2;bool changed=last!=serial;
    if(changed){last=serial;memcpy(data,feed.stereo+at,2048-at);memcpy(data+2048-at,feed.stereo,at);}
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
template<class Interface> struct Handler:Interface{
    ULONG refs=1;unsigned epoch=generation;GUID iid{};
    Handler(const wchar_t *guid){CLSIDFromString(guid,&iid);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void **out) override{
        if(!out)return E_POINTER;*out=nullptr;
        if(!IsEqualIID(riid,IID_IUnknown) && !IsEqualIID(riid,iid))return E_NOINTERFACE;
        *out=static_cast<Interface*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    virtual ~Handler()=default;
    bool current()const{return window && epoch==generation;}
};
static void failure(){if(window){MessageBoxW(window,L"Could not open Psychedelic Mode. Check Microsoft Edge WebView2 Runtime and keep WebView2Loader.dll beside MANTRA.exe.",L"MANTRA",MB_OK);if(window)DestroyWindow(window);}}
struct Message:Handler<ICoreWebView2WebMessageReceivedEventHandler>{
    Message():Handler(L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}"){}
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs *args) override{
        LPWSTR s=nullptr;if(current() && SUCCEEDED(args->TryGetWebMessageAsString(&s))){
            if(!wcscmp(s,L"fullscreen") || (full && !wcscmp(s,L"exit-fullscreen")))fullscreen();
            CoTaskMemFree(s);
        }return S_OK;
    }
};
struct Ready:Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>{
    Ready():Handler(L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}"){}
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr,ICoreWebView2Controller *c) override{
        if(!current())return S_OK;
        if(FAILED(hr)|| !c || FAILED(c->get_CoreWebView2(&browser))){failure();return S_OK;}
        controller=c;c->AddRef();resize();c->put_IsVisible(TRUE);
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(2400),MAKEINTRESOURCEW(10));
        if(!res){failure();return S_OK;}
        auto src=(const char*)LockResource(LoadResource(nullptr,res));int size=SizeofResource(nullptr,res);
        int n=MultiByteToWideChar(CP_UTF8,0,src,size,nullptr,0);std::wstring html(n,0);
        MultiByteToWideChar(CP_UTF8,0,src,size,html.data(),n);
        EventRegistrationToken token{};auto handler=new Message;browser->add_WebMessageReceived(handler,&token);handler->Release();
        if(FAILED(browser->NavigateToString(html.c_str()))){failure();return S_OK;}
        AcquireSRWLockExclusive(&lock);memset(feed.stereo,128,2048);ReleaseSRWLockExclusive(&lock);
        listening=true;SetTimer(window,1,33,nullptr);return S_OK;
    }
};
struct Env:Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>{
    Env():Handler(L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}"){}
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr,ICoreWebView2Environment *env) override{
        if(!current())return S_OK;
        if(FAILED(hr)||!env){failure();return S_OK;}
        auto handler=new Ready;hr=env->CreateCoreWebView2Controller(window,handler);handler->Release();
        if(FAILED(hr))failure();return S_OK;
    }
};
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_TIMER:send_frame();return 0;
    case WM_SIZE:resize();return 0;
    case WM_KEYDOWN:if(w==VK_F11 || (w==VK_ESCAPE && full)){fullscreen();return 0;}break;
    case WM_DESTROY:listening=false;++generation;window=nullptr;full=false;KillTimer(h,1);
        if(controller){controller->Close();controller->Release();controller=nullptr;}
        if(browser){browser->Release();browser=nullptr;}return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
extern "C" void open_visual(HWND owner){
    if(window){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return;}
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"MantraMilkdrop";
    cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));cls.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);RegisterClassW(&cls);
    window=CreateWindowW(cls.lpszClassName,L"MANTRA · Psychedelic Mode",WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,960,620,owner,nullptr,instance,nullptr);if(!window)return;
    wchar_t path[32768],profile[MAX_PATH];
    DWORD len=GetModuleFileNameW(nullptr,path,32768);if(!len || len>=32768 || !wcsrchr(path,L'\\')){failure();return;}
    std::wstring dll(path,wcsrchr(path,L'\\')-path+1);dll+=L"WebView2Loader.dll";
    if(!loader)loader=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Create=decltype(&CreateCoreWebView2EnvironmentWithOptions);
    auto create=loader?(Create)GetProcAddress(loader,"CreateCoreWebView2EnvironmentWithOptions"):nullptr;
    if(!create || FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,profile))){failure();return;}
    auto handler=new Env;HRESULT hr=create(nullptr,(std::wstring(profile)+L"\\MANTRA\\Visualizer").c_str(),nullptr,handler);handler->Release();if(FAILED(hr))failure();
}
