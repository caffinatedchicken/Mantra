// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <string>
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
extern "C" void lyrics_position(const wchar_t *artist,const wchar_t *album,const wchar_t *title,unsigned duration,unsigned ms){
    if(!ready || !browser)return;
    auto record=field(artist)+L"\n"+field(album)+L"\n"+field(title)+L"\n"+std::to_wstring(duration);
    bool changed=previous!=record;
    if(changed){
        previous=record;
        browser->PostWebMessageAsString((L"track\n"+record).c_str());
    }
    static unsigned last=~0u;
    if(last!=ms || changed){last=ms;browser->PostWebMessageAsString(std::to_wstring(ms).c_str());}
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_CLOSE){request_web_close();return 0;}
    if(msg==WM_SIZE){resize();return 0;}
    if(msg==WM_DESTROY){
        ready=false;previous.clear();++generation;window=nullptr;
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
