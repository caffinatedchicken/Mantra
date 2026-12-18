// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <string>
#include <wincrypt.h>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>
#include "WebView2.h"
#include "shield_web.h"
#include "app_theme.h"

static HWND window;
static HMODULE loader;
static ICoreWebView2Controller *controller;
static ICoreWebView2 *browser;
static unsigned generation;
static bool ready;
static std::wstring previous;
static constexpr int page_resource=2401;
static const wchar_t *profile_folder=L"\\MANTRA\\Lyrics";
static void resize(){
    if(controller && window){RECT r;GetClientRect(window,&r);controller->put_Bounds(r);}
}
static void failure(){
    if(window){MessageBoxW(window,L"Could not open Lyrics. Check the WebView2 Runtime and WebView2Loader.dll.",L"MANTRA",MB_OK);if(window)DestroyWindow(window);}
}
static std::wstring css_color(COLORREF c){
    wchar_t hex[8];swprintf(hex,8,L"#%02x%02x%02x",GetRValue(c),GetGValue(c),GetBValue(c));return hex;
}
extern "C" void lyrics_theme(){
    if(!ready || !browser)return;
    LOGFONTW type{};theme_type(&type);
    browser->PostWebMessageAsString((L"theme\n"+css_color(theme_background())+L"\n"+css_color(theme_surface())+L"\n"+css_color(theme_ink())+
        L"\n"+type.lfFaceName+L"\n"+std::to_wstring(type.lfWeight)+L"\n"+(type.lfItalic?L"italic":L"normal")+
        L"\n"+(type.lfUnderline?L"underline ":L"")+(type.lfStrikeOut?L"line-through":L"")).c_str());
}
static void on_ready(){}
static void on_message(const wchar_t *s){if(!wcscmp(s,L"ready")){ready=true;lyrics_theme();}}
#include "web_panel.h"

static std::wstring field(const wchar_t *s){
    std::wstring value=s;
    for(auto &c:value)if(c==L'\n' || c==L'\r')c=L' ';
    return value;
}
HBITMAP lyrics_cover(const wchar_t *path,const wchar_t *album);

// Send only fixed-size, decoded BGRX pixels to WebView2, never an image URL,
// embedded metadata, a server ID or the local playback path.
static std::wstring cover_pixels(HBITMAP bitmap){
    constexpr int side=256;
    BITMAPINFO info{};
    auto &header=info.bmiHeader;
    header.biSize=sizeof(header);header.biWidth=side;header.biHeight=-side;
    header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
    std::vector<BYTE> pixels(side*side*4);
    HDC dc=CreateCompatibleDC(nullptr);
    if(!dc)return {};
    int rows=GetDIBits(dc,bitmap,0,side,pixels.data(),&info,DIB_RGB_COLORS);
    DeleteDC(dc);
    if(rows!=side)return {};
    DWORD length=0,flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    if(!CryptBinaryToStringW(pixels.data(),(DWORD)pixels.size(),flags,nullptr,&length) || !length)return {};
    std::wstring data(length,0);
    if(!CryptBinaryToStringW(pixels.data(),(DWORD)pixels.size(),flags,data.data(),&length))return {};
    data.resize(length);
    return L"art\n"+data;
}
struct Artwork {
    unsigned serial;
    std::wstring pixels;
    std::atomic<bool> ready{false};
};
static std::shared_ptr<Artwork> loading;
static std::wstring previous_path;
static unsigned serial;
static bool need_cover;

// At most one read in flight. Rapid skips replace the pending selection.
static void poll_artwork(const wchar_t *album){
    if(loading){
        if(!loading->ready)return;
        if(loading->serial==serial && !loading->pixels.empty())
            browser->PostWebMessageAsString(loading->pixels.c_str());
        loading.reset();
    }
    if(!need_cover)return;
    need_cover=false;
    try{
        auto work=std::make_shared<Artwork>();
        work->serial=serial;
        std::thread([work,path=previous_path,name=std::wstring(album)]{
            HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            HBITMAP image=nullptr;
            try{
                image=lyrics_cover(path.c_str(),name.c_str());
                if(image)work->pixels=cover_pixels(image);
            }catch(...){}
            if(image)DeleteObject(image);
            if(SUCCEEDED(com))CoUninitialize();
            work->ready=true;
        }).detach();
        loading=work;
    }catch(...){}
}
extern "C" void lyrics_position(const wchar_t *path,const wchar_t *artist,const wchar_t *album,const wchar_t *title,unsigned duration,unsigned ms){
    if(!ready || !browser)return;
    auto record=field(artist)+L"\n"+field(album)+L"\n"+field(title)+L"\n"+std::to_wstring(duration);
    bool changed=previous!=record || previous_path!=path;
    if(changed){
        previous=record;previous_path=path;
        ++serial;need_cover=!previous_path.empty();
        browser->PostWebMessageAsString((L"track\n"+record).c_str());
    }
    poll_artwork(album);
    static unsigned last=~0u;
    if(last!=ms || changed){last=ms;browser->PostWebMessageAsString(std::to_wstring(ms).c_str());}
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_CLOSE){request_web_close();return 0;}
    if(msg==WM_SIZE){resize();return 0;}
    if(msg==WM_DESTROY){
        ready=false;previous.clear();previous_path.clear();need_cover=false;++serial;++generation;window=nullptr;
        if(controller){controller->Close();controller->Release();controller=nullptr;}
        if(browser){browser->Release();browser=nullptr;}
        return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
extern "C" void close_lyrics_for_shield(){request_web_close();}
extern "C" void open_lyrics(HWND owner){
    if(!shield_allow_web(owner))return;
    if(window && close_requested)return;
    if(window){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return;}
    WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpszClassName=L"MantraLyrics";cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    cls.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);RegisterClassW(&cls);
    window=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"MANTRA · Lyrics",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        CW_USEDEFAULT,CW_USEDEFAULT,470,560,owner,nullptr,cls.hInstance,nullptr);
    if(window)start_web_panel();
}
