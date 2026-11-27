/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <shlobj.h>
#include <commdlg.h>
#include <commctrl.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "audio.h"
#include "track_action.h"

enum { ID_OPEN_FLAC=100, ALBUM_ADD, PLAY, PAUSE, STOP, DEVICE, ALBUMS, TRACKS, REFRESH, RETRY96, ALWAYS96 };
static HWND win, devices, albums, tracks, signal, now, pause_button, retry_button, always_button;
static HFONT font, heading;
static HBRUSH dark, panel;
static HANDLE thread;
static Playback job;
static BOOL album_selection;
static wchar_t selected[32768], playing_path[32768];
static int album_start;
static HWND seek_bar, time_label;
static unsigned shown_track;
static BOOL dragging;
static void stop_worker(void) {
    if(thread){
        SetEvent(job.stop);WaitForSingleObject(thread,INFINITE);
        CloseHandle(thread);CloseHandle(job.stop);thread=NULL;
    }
    ++job.generation;
    dragging=FALSE;
    if(GetCapture()==seek_bar)ReleaseCapture();
    job.progress_total=0;
    if(seek_bar){
        EnableWindow(seek_bar,FALSE);
        SendMessageW(seek_bar,TBM_SETPOS,TRUE,0);
        SetWindowTextW(time_label,L"--:-- / --:--");
    }
}
static const wchar_t regpath[]=L"Software\\MANTRA\\Phase1\\Albums";

static HWND control(const wchar_t *cls,const wchar_t *text,DWORD style,int id,int x,int y,int w,int h) {
    HWND c=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,win,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);
    return c;
}
static void status(const wchar_t *s){SetWindowTextW(signal,s);}
static void halt(void) {
    stop_worker();
    ShowWindow(retry_button,SW_HIDE);
    for(unsigned i=0;i<job.following_count;i++)free(job.following[i]);
    free(job.following);job.following=NULL;job.following_count=0;
    SetWindowTextW(pause_button,L"Pause");
}
/* Endpoint IDs are stable across launches; friendly names need not be unique. */
static const wchar_t policy_key[]=L"Software\\MANTRA\\Phase1\\OutputRates";
static const wchar_t *selected_endpoint(void) {
    LRESULT i=SendMessageW(devices,CB_GETCURSEL,0,0);
    if(i==CB_ERR)return NULL;
    LRESULT id=SendMessageW(devices,CB_GETITEMDATA,i,0);
    return id==CB_ERR ? NULL : (const wchar_t*)id;
}
static void load_output_policy(void){
    const wchar_t *id=selected_endpoint();
    DWORD value=0, size=sizeof(value);
    BOOL checked=id && RegGetValueW(HKEY_CURRENT_USER,policy_key,id,RRF_RT_REG_DWORD,NULL,&value,&size)==ERROR_SUCCESS && value==1;
    SendMessageW(always_button,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);
    EnableWindow(always_button,id!=NULL);
}
static BOOL save_output_policy(BOOL checked){
    const wchar_t *id=selected_endpoint();
    DWORD value=checked?1:0;
    return id && RegSetKeyValueW(HKEY_CURRENT_USER,policy_key,id,REG_DWORD,&value,sizeof(value))==ERROR_SUCCESS;
}
static void list_devices(void) {
    IMMDeviceEnumerator *e=NULL; IMMDeviceCollection *list=NULL;
    UINT count=0;
    int old=(int)SendMessageW(devices,CB_GETCOUNT,0,0);
    for(int i=0;i<old;i++) CoTaskMemFree((void*)SendMessageW(devices,CB_GETITEMDATA,i,0));
    SendMessageW(devices,CB_RESETCONTENT,0,0);
    if(SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&e))
       && SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e,eRender,DEVICE_STATE_ACTIVE,&list)))
        IMMDeviceCollection_GetCount(list,&count);
    for(UINT i=0;i<count;i++) {
        IMMDevice *d=NULL; IPropertyStore *props=NULL; LPWSTR id=NULL;
        PROPVARIANT v; PropVariantInit(&v);
        if(SUCCEEDED(IMMDeviceCollection_Item(list,i,&d)) && SUCCEEDED(IMMDevice_GetId(d,&id))) {
            if(SUCCEEDED(IMMDevice_OpenPropertyStore(d,STGM_READ,&props))) IPropertyStore_GetValue(props,&PKEY_Device_FriendlyName,&v);
            wchar_t label[256]; _snwprintf(label,255,L"%.254ls",v.vt==VT_LPWSTR?v.pwszVal:L"Audio device");label[255]=0;
            LRESULT idx=SendMessageW(devices,CB_ADDSTRING,0,(LPARAM)label);
            if(idx>=0) SendMessageW(devices,CB_SETITEMDATA,idx,(LPARAM)id); else CoTaskMemFree(id);
        }
        PropVariantClear(&v); if(props) IPropertyStore_Release(props); if(d) IMMDevice_Release(d);
    }
    if(list) IMMDeviceCollection_Release(list);
    if(e) IMMDeviceEnumerator_Release(e);
    SendMessageW(devices,CB_SETCURSEL,0,0);
    load_output_policy();
}
static void snapshot_album(void) {
    if(!album_selection)return;
    album_start=(int)SendMessageW(tracks,LB_GETCURSEL,0,0);
    int total=(int)SendMessageW(tracks,LB_GETCOUNT,0,0);
    const wchar_t *slash=wcsrchr(selected,L'\\');
    if(album_start<0 || total<=album_start+1 || !slash)return;
    size_t prefix=(size_t)(slash-selected)+1;
    job.following=calloc((size_t)(total-album_start-1),sizeof(*job.following));
    if(!job.following)return;
    for(int i=album_start+1;i<total;i++){
        LRESULT len=SendMessageW(tracks,LB_GETTEXTLEN,i,0);
        if(len<0 || prefix+len>=32768)break;
        wchar_t *path=calloc(prefix+(size_t)len+1,sizeof(wchar_t));
        if(!path)break;
        wmemcpy(path,selected,prefix);
        SendMessageW(tracks,LB_GETTEXT,i,(LPARAM)(path+prefix));
        job.following[job.following_count++]=path;
    }
}
static void start_worker(void) {
    job.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!job.stop){status(L"Cannot create playback session.");return;}
    status(job.convert ? L"Starting 96 kHz playback..." : L"Opening FLAC and checking the selected device...");
    SetWindowTextW(now,job.file);
    thread=CreateThread(NULL,0,play_audio,&job,0,NULL);
    if(!thread){CloseHandle(job.stop);status(L"Cannot start playback worker.");}
}
static void play(int convert) {
    halt();
    int i=(int)SendMessageW(devices,CB_GETCURSEL,0,0);
    if(i<0 || !selected[0]) {status(L"Choose an output device and a FLAC file first.");return;}
    const wchar_t *id=(const wchar_t*)SendMessageW(devices,CB_GETITEMDATA,i,0);
    if(!id || wcslen(id)>=1024){status(L"Cannot identify this device.");return;}
    job.base_index=shown_track=job.seek_fraction=0;
    snapshot_album();wcscpy(playing_path,selected);
    wcscpy(job.device,id); wcscpy(job.file,selected);job.window=win;job.paused=0;job.convert=convert;
    job.always96=SendMessageW(always_button,BM_GETCHECK,0,0)==BST_CHECKED;
    SendMessageW(devices,CB_GETLBTEXT,i,(LPARAM)job.label);
    start_worker();
}
static void open_file(void) {
    wchar_t path[32768]=L"";
    OPENFILENAMEW o={0};o.lStructSize=sizeof(o);o.hwndOwner=win;o.lpstrFile=path;o.nMaxFile=32768;
    o.lpstrFilter=L"FLAC audio\0*.flac\0\0";o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(GetOpenFileNameW(&o)){album_selection=FALSE;wcscpy(selected,path);play(0);}
}
static void load_tracks(void) {
    int i=(int)SendMessageW(albums,LB_GETCURSEL,0,0);
    SendMessageW(tracks,LB_RESETCONTENT,0,0); selected[0]=0;
    if(i<0)return;
    wchar_t folder[MAX_PATH],pattern[MAX_PATH+10];
    SendMessageW(albums,LB_GETTEXT,i,(LPARAM)folder);
    swprintf(pattern,MAX_PATH+10,L"%ls\\*.flac",folder);
    WIN32_FIND_DATAW ent;HANDLE h=FindFirstFileW(pattern,&ent);
    if(h!=INVALID_HANDLE_VALUE){
        do{if(!(ent.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))SendMessageW(tracks,LB_ADDSTRING,0,(LPARAM)ent.cFileName);}while(FindNextFileW(h,&ent));
        FindClose(h);
    }
    SendMessageW(tracks,LB_SETCURSEL,0,0);
    if(SendMessageW(tracks,LB_GETCOUNT,0,0)==0)status(L"No FLAC tracks in this folder. Add the folder containing the tracks.");
}
static void choose_track(void) {
    ShowWindow(retry_button,SW_HIDE);
    int a=(int)SendMessageW(albums,LB_GETCURSEL,0,0), t=(int)SendMessageW(tracks,LB_GETCURSEL,0,0);
    if(a<0||t<0)return;
    album_selection=TRUE;
    wchar_t folder[MAX_PATH],name[MAX_PATH];
    SendMessageW(albums,LB_GETTEXT,a,(LPARAM)folder);SendMessageW(tracks,LB_GETTEXT,t,(LPARAM)name);
    swprintf(selected,32768,L"%ls\\%ls",folder,name);
}
static void add_album(void) {
    BROWSEINFOW b={0};b.hwndOwner=win;b.lpszTitle=L"Select one album folder containing FLAC tracks";b.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE item=SHBrowseForFolderW(&b);if(!item)return;
    wchar_t path[MAX_PATH];BOOL ok=SHGetPathFromIDListW(item,path);CoTaskMemFree(item);if(!ok)return;
    LRESULT i=SendMessageW(albums,LB_FINDSTRINGEXACT,-1,(LPARAM)path);
    if(i==LB_ERR){
        i=SendMessageW(albums,LB_ADDSTRING,0,(LPARAM)path);
        HKEY key;
        if(i>=0 && RegCreateKeyExW(HKEY_CURRENT_USER,regpath,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)==ERROR_SUCCESS){
            RegSetValueExW(key,path,0,REG_SZ,(BYTE*)path,(DWORD)((wcslen(path)+1)*sizeof(wchar_t)));RegCloseKey(key);
        }
    }
    SendMessageW(albums,LB_SETCURSEL,i,0);load_tracks();choose_track();
}
static void show_time(ULONGLONG frame,ULONGLONG total,unsigned rate) {
    wchar_t label[64];
    ULONGLONG elapsed=frame/rate, duration=total/rate;
    swprintf(label,64,L"%llu:%02llu / %llu:%02llu",elapsed/60,elapsed%60,duration/60,duration%60);
    SetWindowTextW(time_label,label);
}
static void refresh_position(void) {
    AcquireSRWLockShared(&job.progress_lock);
    ULONGLONG frame=job.progress_frame,total=job.progress_total;
    unsigned rate=job.progress_rate,track=job.progress_track;
    ReleaseSRWLockShared(&job.progress_lock);
    BOOL active=thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT && total && rate && track==shown_track;
    EnableWindow(seek_bar,active);
    if(!active)return;
    if(dragging)frame=total*(unsigned)SendMessageW(seek_bar,TBM_GETPOS,0,0)/10000;
    else SendMessageW(seek_bar,TBM_SETPOS,TRUE,(LPARAM)(frame*10000/total));
    show_time(frame,total,rate);
}
static void seek_current(unsigned fraction) {
    if(!thread || !IsWindowEnabled(seek_bar))return;
    stop_worker();
    wcscpy(job.file,playing_path);
    job.base_index=shown_track;
    job.seek_fraction=fraction;
    start_worker();
}
static unsigned pointer_position(HWND bar,LPARAM lp) {
    RECT channel;
    SendMessageW(bar,TBM_GETCHANNELRECT,0,(LPARAM)&channel);
    int x=GET_X_LPARAM(lp);
    if(x<=channel.left)return 0;
    if(x>=channel.right)return 10000;
    return (unsigned)(x-channel.left)*10000/(channel.right-channel.left);
}
static LRESULT CALLBACK slider_input(HWND bar,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
    if(msg==WM_LBUTTONDOWN){
        SetFocus(bar);SetCapture(bar);dragging=TRUE;
    }
    if(dragging && (msg==WM_LBUTTONDOWN || msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP)){
        unsigned fraction=pointer_position(bar,lp);
        SendMessageW(bar,TBM_SETPOS,TRUE,fraction);
        refresh_position();
        if(msg==WM_LBUTTONUP){dragging=FALSE;ReleaseCapture();seek_current(fraction);}
        return 0;
    }
    if(msg==WM_CAPTURECHANGED)dragging=FALSE;
    return DefSubclassProc(bar,msg,wp,lp);
}
static void init_ui(void){
    font=CreateFontW(-16,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    heading=CreateFontW(-30,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    dark=CreateSolidBrush(RGB(27,25,24));panel=CreateSolidBrush(RGB(47,43,40));
    HWND emblem=control(L"STATIC",L"",SS_ICON,0,20,17,32,32);
    SendMessageW(emblem,STM_SETICON,(WPARAM)LoadIconW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(1)),0);
    HWND title=control(L"STATIC",L"MANTRA",0,0,65,13,200,42);SendMessageW(title,WM_SETFONT,(WPARAM)heading,TRUE);
    control(L"STATIC",L"Output device",0,0,20,66,130,22);
    devices=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,DEVICE,150,62,415,240);
    control(L"BUTTON",L"Refresh",WS_TABSTOP,REFRESH,580,61,100,30);
    control(L"BUTTON",L"Open FLAC...",WS_TABSTOP,ID_OPEN_FLAC,20,105,138,34);
    control(L"BUTTON",L"Add album folder...",WS_TABSTOP,ALBUM_ADD,170,105,175,34);
    always_button=control(L"BUTTON",L"Always play 192 kHz at 96 kHz",BS_AUTOCHECKBOX|WS_TABSTOP,ALWAYS96,355,105,325,34);
    control(L"STATIC",L"Album folders",0,0,20,157,295,22);
    control(L"STATIC",L"Tracks",0,0,355,157,325,22);
    DWORD liststyle=LBS_NOTIFY|LBS_SORT|WS_VSCROLL|WS_TABSTOP|WS_BORDER|LBS_NOINTEGRALHEIGHT;
    albums=control(L"LISTBOX",L"",liststyle,ALBUMS,20,184,320,140);
    tracks=control(L"LISTBOX",L"",liststyle,TRACKS,355,184,325,140);
    control(L"BUTTON",L"Play",WS_TABSTOP,PLAY,20,343,95,34);
    pause_button=control(L"BUTTON",L"Pause",WS_TABSTOP,PAUSE,125,343,95,34);
    control(L"BUTTON",L"Stop",WS_TABSTOP,STOP,230,343,95,34);
    retry_button=control(L"BUTTON",L"Play at 96 kHz",WS_TABSTOP,RETRY96,355,343,175,34);
    ShowWindow(retry_button,SW_HIDE);
    seek_bar=control(TRACKBAR_CLASSW,L"Playback position",WS_TABSTOP|TBS_NOTICKS,0,20,388,515,32);
    time_label=control(L"STATIC",L"--:-- / --:--",SS_RIGHT,0,540,390,140,24);
    SendMessageW(seek_bar,TBM_SETRANGEMAX,FALSE,10000);
    SendMessageW(seek_bar,TBM_SETLINESIZE,0,100);
    SetWindowSubclass(seek_bar,slider_input,1,0);
    EnableWindow(seek_bar,FALSE);SetTimer(win,1,120,NULL);
    now=control(L"STATIC",L"",SS_PATHELLIPSIS,0,20,432,660,24);
    control(L"STATIC",L"Signal Path",0,0,20,466,130,22);
    signal=control(L"STATIC",L"Select your DAC, then open a local FLAC.",0,0,20,493,660,110);
    list_devices();
    HKEY key;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,regpath,0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS){
        for(DWORD i=0;;i++){
            wchar_t path[MAX_PATH];DWORD chars=MAX_PATH;
            LONG rc=RegEnumValueW(key,i,path,&chars,NULL,NULL,NULL,NULL);
            if(rc==ERROR_NO_MORE_ITEMS)break;
            if(rc==ERROR_SUCCESS)SendMessageW(albums,LB_ADDSTRING,0,(LPARAM)path);
            else if(rc!=ERROR_MORE_DATA)break;
        }
        RegCloseKey(key);
    }
    SendMessageW(albums,LB_SETCURSEL,0,0);load_tracks();choose_track();
}
static LRESULT CALLBACK wnd(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:win=h;init_ui();return 0;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:{
        HDC dc=(HDC)wp;BOOL box=msg==WM_CTLCOLORLISTBOX;
        SetTextColor(dc,RGB(244,225,202));SetBkColor(dc,box?RGB(47,43,40):RGB(27,25,24));return (LRESULT)(box?panel:dark);}
    case WM_ERASEBKGND:{RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,dark);return 1;}
    case WM_TIMER:refresh_position();return 0;
    case WM_HSCROLL:
        if((HWND)lp==seek_bar && LOWORD(wp)!=TB_ENDTRACK)
            seek_current((unsigned)SendMessageW(seek_bar,TBM_GETPOS,0,0));
        return 0;
    case WM_COMMAND:
        switch(LOWORD(wp)){
        case ID_OPEN_FLAC:open_file();break;
        case ALBUM_ADD:add_album();break;
        case ALWAYS96:if(HIWORD(wp)==BN_CLICKED){
            BOOL checked=SendMessageW(always_button,BM_GETCHECK,0,0)==BST_CHECKED;
            if(!save_output_policy(checked)){
                load_output_policy();status(L"Could not save this device preference.");
            }else if(checked && IsWindowVisible(retry_button) && wcscmp(job.file,selected)==0) {
                play(1);
            }
        }break;
        case RETRY96:if(HIWORD(wp)==BN_CLICKED && IsWindowVisible(retry_button) && wcscmp(job.file,selected)==0)play(1);break;
        case PLAY:play(0);break;
        case STOP:halt();status(L"Stopped. Exclusive output released.");break;
        case REFRESH:halt();list_devices();status(L"Choose an output device.");break;
        case DEVICE:if(HIWORD(wp)==CBN_SELCHANGE){halt();load_output_policy();status(L"Output changed. Press Play to open a new session.");}break;
        case ALBUMS:if(HIWORD(wp)==LBN_SELCHANGE){load_tracks();choose_track();}break;
        case TRACKS:{
            /* Moving focus to Retry must leave that button available for the click. */
            enum TrackAction action=track_action(HIWORD(wp));
            if(action!=TRACK_IGNORE) choose_track();
            if(action==TRACK_PLAY) play(0);
            break;
        }
        case PAUSE:if(thread&&WaitForSingleObject(thread,0)==WAIT_TIMEOUT){
            LONG value=!InterlockedCompareExchange(&job.paused,0,0);InterlockedExchange(&job.paused,value);
            SetWindowTextW(pause_button,value?L"Resume":L"Pause");
        }break;
        }return 0;
    case WM_OFFER_96:
        if(wp==job.generation && wcscmp(selected,job.file)==0) ShowWindow(retry_button,SW_SHOW);
        return 0;
    case WM_ALBUM_POSITION:
        if(wp==job.generation && lp>0 && (unsigned)lp<=job.following_count){
            shown_track=(unsigned)lp;
            if(dragging){dragging=FALSE;ReleaseCapture();}
            const wchar_t *path=job.following[lp-1];
            if(album_selection && wcscmp(playing_path,selected)==0){
                SendMessageW(tracks,LB_SETCURSEL,album_start+lp,0);choose_track();
            }
            wcscpy(playing_path,path);SetWindowTextW(now,path);
        }
        return 0;
    case WM_TRACK_ENDED:
        if(wp==job.generation && album_selection && wcscmp(selected,playing_path)==0) {
            int t=(int)SendMessageW(tracks,LB_GETCURSEL,0,0);
            if(t>=0 && t+1<SendMessageW(tracks,LB_GETCOUNT,0,0)){
                SendMessageW(tracks,LB_SETCURSEL,t+1,0);choose_track();play(0);
            }
        }
        return 0;
    case WM_AUDIO:{Notice *n=(Notice*)lp;if(n->generation==job.generation)status(n->text);free(n);return 0;}
    case WM_DESTROY:halt();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR cmd,int show){
    (void)previous;(void)cmd;SetProcessDPIAware();
    if(FAILED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED)))return 1;
    INITCOMMONCONTROLSEX controls={sizeof(controls),ICC_BAR_CLASSES};
    if(!InitCommonControlsEx(&controls))return 1;
    WNDCLASSW c={0};c.lpfnWndProc=wnd;c.hInstance=instance;c.lpszClassName=L"MantraPhaseOne";
    c.hCursor=LoadCursorW(NULL,IDC_ARROW);c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));RegisterClassW(&c);
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT r={0,0,705,610};AdjustWindowRect(&r,style,FALSE);
    HWND h=CreateWindowW(c.lpszClassName,L"MANTRA   /   Local listening preview 0.9",style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,instance,NULL);
    if(!h){CoUninitialize();return 1;} ShowWindow(h,show);
    MSG m;while(GetMessageW(&m,NULL,0,0)>0){if(!IsDialogMessageW(h,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    CoUninitialize();return 0;
}
