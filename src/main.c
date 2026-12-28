/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <winsock2.h>
#include "share_stream.h"
#include "shield_picker.h"
#include <windows.h>
#include <dwmapi.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <shlobj.h>
#include <commdlg.h>
#include <commctrl.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <wchar.h>
#include "audio.h"
#include "listening_api.h"
#include "app_theme.h"
#include <wtsapi32.h>
extern void egg_init(void);
extern void egg_panel(HWND);
extern void egg_tick(BOOL);
extern void egg_registered(BOOL);
#include <ntsecapi.h>
#include "skin_palette.h"
#include "temple_view.h"
#include "temple_skins.h"
#include "mp3_path.h"
#include "track_caption.h"
#include "play_order.h"
#include "track_action.h"

#define MANTRA_BUILD L"0.58"
enum { ID_OPEN_FLAC=100, ALBUM_ADD, PLAY, PAUSE, STOP, DEVICE, ALBUMS, TRACKS, REFRESH, RETRY96, ALWAYS96, REMOVE_ROOT, PLAYLIST, CLEAR_LIST, PREVIOUS, NEXT, SHUFFLE, REPEAT, TUNING, ROULETTE, FLOAT_LIBRARY, FLOAT_QUEUE, SAVE_NAMED, ADD_NAMED, NAVIDROME, NAV_SEARCH, VISUALIZER, CACHE_SETTINGS, AMPACHE, ARRANGE_WINDOWS, TUNE440,TUNE432,SHOW_SIGNAL_PATH,PLAYER_MENU,ABOUT_MANTRA,LYRICS,RABBIT,EXPORT_PLAYLIST,MODE_EXCLUSIVE,MODE_SHARED,OPEN_EQ,EGG_MENU, AMBIENT_OFF, AMBIENT_SUBTLE, AMBIENT_NORMAL, AMBIENT_VIVID, SOUNDSCAPES, AUDIOBOOKS, GOLDEN_TEMPLE, GOLDEN_TEMPLE_CLASSIC, TEMPLE_GROVE, TEMPLE_CRYPT, TEMPLE_ASTRAL };
extern void forge_playlist(HWND,int,const wchar_t* (*)(int));
extern void forge_close(void);
extern int forge_key(MSG*);
static BOOL show_path,detail_status;
static int status_height;
enum { MENU_FIRST=600, MENU_LIMIT=620 };
extern int stream_light_state(void);
extern void clear_stream_lights(void);
static HWND front_plate,volume_bar,volume_label;
static HMENU player_menu;
static BOOL heading_menu_open;
static HWND win, albums, tracks, signal, pause_button, retry_button;
static HWND remove_button,playlist;
static BOOL queue_selected,queue_playing;
static UINT track_drag_msg;
static int drag_row=-1;
#include <stdbool.h>
extern void clear_marks(HWND);
extern void toggle_mark(HWND,HTREEITEM);
extern bool has_marks(void);
extern bool is_marked(HTREEITEM);
extern void forget_mark(HTREEITEM);
extern bool drop_albums(HWND,HTREEITEM,int (*)(const wchar_t*));
extern bool write_m3u(const wchar_t*,int,const wchar_t* (*)(int));
extern bool add_m3u(const wchar_t*,int (*)(const wchar_t*));
extern void server_dialog(HWND,int);
extern void nav_view(HTREEITEM);
extern bool nav_poll(HWND,HWND);
extern const wchar_t *nav_row(HWND,int);
extern void cancel_drops(void);
extern int finish_drop(int (*)(const wchar_t*));
extern void nav_fill_tick(void);
extern void nav_search(const wchar_t*);
static HWND nav_search_box;
extern int cache_percent(void);
extern void cache_settings(HWND);
extern void open_lyrics(HWND);
extern void lyrics_position(const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*,unsigned,unsigned,BOOL);
extern void open_visual(HWND);
extern void nav_load(HWND);
extern bool nav_expand(HTREEITEM);
extern bool nav_remove(HTREEITEM);
static HTREEITEM album_drag;
typedef struct {HWND h; int x,y,width,height;} Anchor;
static Anchor anchors[64];
static int anchors_count;
static HFONT font, heading;
static HBRUSH dark, panel;
enum {SKIN_ROLL=900,SKIN_LOCK,SKIN_SAVE=SKIN_LOCK+6,SKIN_RESTORE,SKIN_EXPORT,SKIN_IMPORT,SKIN_ANALOG,SKIN_PHOSPHOR,SKIN_OBSIDIAN,SKIN_SILVER,SKIN_TEXT,SKIN_TEXT_RESET,SKIN_DEFAULT};
static SkinPalette skin={360,360,360};
#define SKIN_BG skin_color(skin.bg,20,37,RGB(27,25,24))
#define SKIN_PANEL skin_color(skin.display,34,60,RGB(47,43,40))
#define SKIN_ACTIVE skin_color(skin.display,54,94,RGB(103,65,48))
static HFONT text_font;
static COLORREF text_color;
#define SKIN_INK (text_font?text_color:faces[face_id].ink)
static void attach_skin_menu(HMENU);
static void layout_panels(void);

static HANDLE thread;
static Playback job;
static BOOL album_selection;
static wchar_t selected[32768], playing_path[32768];
static int *order_rows;
static BOOL shuffle_on;
static enum RepeatMode repeat_mode;
static unsigned seed;
static HTREEITEM playing_folder;
static HWND previous_button,next_button,repeat_button,shuffle_button;
static HWND seek_bar, time_label;
static unsigned shown_track;
static BOOL dragging;
#include "album_tags.h"
// Keep ordinary file access and activation of adapter protection mutually exclusive.
static BOOL native_file_access(const wchar_t *path,HANDLE *lease){
    GUID adapter;
    return shield_request_mode(&adapter,lease)==ERROR_SUCCESS &&
           (*lease || shield_plain_local(path));
}
#include "track_display.h"
#include "front_plate.h"
#include "transport_icons.h"
static void stop_worker(void) {
    listening_finish();
    if(thread){
        SetEvent(job.stop);WaitForSingleObject(thread,INFINITE);
        CloseHandle(thread);CloseHandle(job.stop);thread=NULL;
    }
    clear_stream_lights();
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
    HWND c=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,x,y,w,h,win,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);
    if(c && anchors_count<64)anchors[anchors_count++]=(Anchor){c,x,y,w,h};
    return c;
}
static void status(const wchar_t *s){
    detail_status=!wcsncmp(s,L"Signal Path · ",14);
    int lines=1;for(const wchar_t *p=s;*p;p++)if(*p==L'\n')++lines;
    int height=detail_status?(show_path?99:0):min(99,lines*21+4);
    if(!*s)height=0;
    SetWindowTextW(signal,s);
    if(status_height!=height){
        status_height=height;layout_panels();
    }
}
#include "playlist.h"
static void halt(void) {
    stop_worker();queue_playing=FALSE;
    ShowWindow(retry_button,SW_HIDE);layout_panels();
    for(unsigned i=0;i<job.following_count;i++)free(job.following[i]);
    free(job.following);job.following=NULL;job.following_count=0;
    free(order_rows);order_rows=NULL;playing_folder=NULL;
}
/* Endpoint IDs are stable across launches; friendly names need not be unique. */
static const wchar_t policy_key[]=L"Software\\MANTRA\\Phase1\\OutputRates";
typedef struct {LPWSTR id;wchar_t label[256];} OutputDevice;
static OutputDevice *outputs;
static UINT output_count,output_index;
static HMENU audio_menu,output_menu,tuning_menu;
static HMENU mode_menu;
#include "eq_dialog.h"
static BOOL always96;
enum {OUTPUT_BASE=10000,OUTPUT_LIMIT=60000};
static const wchar_t *selected_endpoint(void){
    return output_index<output_count?outputs[output_index].id:NULL;
}
static HWND world_window;
static void world_open(HWND owner);
static void world_reset(void);
static void world_follow(unsigned at);
static void world_end_book(void);
#include "soundscape_dialog.h"
#include "book_dialog.h"
#include "world_dialog.h"
static void load_output_policy(void){
    const wchar_t *id=selected_endpoint();
    DWORD value=0, size=sizeof(value);
    BOOL checked=id && RegGetValueW(HKEY_CURRENT_USER,policy_key,id,RRF_RT_REG_DWORD,NULL,&value,&size)==ERROR_SUCCESS && value==1;
    always96=checked;CheckMenuItem(audio_menu,ALWAYS96,MF_BYCOMMAND|(checked?MF_CHECKED:0));
    EnableMenuItem(audio_menu,ALWAYS96,MF_BYCOMMAND|(id && !job.shared?MF_ENABLED:MF_GRAYED));
}
static BOOL save_output_policy(BOOL checked){
    const wchar_t *id=selected_endpoint();
    DWORD value=checked?1:0;
    return id && RegSetKeyValueW(HKEY_CURRENT_USER,policy_key,id,REG_DWORD,&value,sizeof(value))==ERROR_SUCCESS;
}
static void list_devices(void) {
    IMMDeviceEnumerator *e=NULL; IMMDeviceCollection *list=NULL;
    UINT count=0;
    const wchar_t *previous=selected_endpoint();
    wchar_t *keep=previous?_wcsdup(previous):NULL;
    if(!keep){
        wchar_t saved[1024];DWORD bytes=sizeof(saved);
        if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"OutputDevice",RRF_RT_REG_SZ,NULL,saved,&bytes)==ERROR_SUCCESS)
            keep=_wcsdup(saved);
    }
    for(UINT i=0;i<output_count;i++)CoTaskMemFree(outputs[i].id);
    free(outputs);outputs=NULL;output_count=output_index=0;
    while(GetMenuItemCount(output_menu)>0)DeleteMenu(output_menu,0,MF_BYPOSITION);
    if(SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&e))
       && SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e,eRender,DEVICE_STATE_ACTIVE,&list)))
        IMMDeviceCollection_GetCount(list,&count);
    if(count>OUTPUT_LIMIT-OUTPUT_BASE)count=OUTPUT_LIMIT-OUTPUT_BASE;
    outputs=calloc(count,sizeof(*outputs));
    for(UINT i=0;outputs && i<count;i++) {
        IMMDevice *d=NULL; IPropertyStore *props=NULL; LPWSTR id=NULL;
        PROPVARIANT v; PropVariantInit(&v);
        if(SUCCEEDED(IMMDeviceCollection_Item(list,i,&d)) && SUCCEEDED(IMMDevice_GetId(d,&id))) {
            if(SUCCEEDED(IMMDevice_OpenPropertyStore(d,STGM_READ,&props))) IPropertyStore_GetValue(props,&PKEY_Device_FriendlyName,&v);
            wchar_t label[256]; _snwprintf(label,255,L"%.254ls",v.vt==VT_LPWSTR?v.pwszVal:L"Audio device");label[255]=0;
            outputs[output_count].id=id;wcscpy(outputs[output_count].label,label);
            if(keep && !wcscmp(keep,id))output_index=output_count;
            AppendMenuW(output_menu,MF_STRING,OUTPUT_BASE+output_count,label);++output_count;
        }
        PropVariantClear(&v); if(props) IPropertyStore_Release(props); if(d) IMMDevice_Release(d);
    }
    if(list) IMMDeviceCollection_Release(list);
    if(e) IMMDeviceEnumerator_Release(e);
    free(keep);
    if(output_count)CheckMenuRadioItem(output_menu,OUTPUT_BASE,OUTPUT_BASE+output_count-1,OUTPUT_BASE+output_index,MF_BYCOMMAND);
    else AppendMenuW(output_menu,MF_GRAYED,0,L"No active output devices");
    AppendMenuW(output_menu,MF_SEPARATOR,0,NULL);AppendMenuW(output_menu,MF_STRING,REFRESH,L"Refresh devices");
    load_output_policy();
}
static int snapshot_album(void) {
    HWND list=queue_selected ? playlist : tracks;
    int listed=queue_selected || album_selection;
    int count=listed ? (int)SendMessageW(list,LB_GETCOUNT,0,0) : 1;
    int start=listed ? (int)SendMessageW(list,LB_GETCURSEL,0,0) : 0;
    if(start<0 || start>=count)return 0;
    order_rows=calloc(count,sizeof(*order_rows));
    job.following=calloc(count,sizeof(*job.following));
    if(!order_rows || !job.following)return 0;
    make_order(order_rows,count,start,shuffle_on,&seed);
    job.base_index=shown_track=shuffle_on ? 0 : (unsigned)start;
    playing_folder=album_selection ? TreeView_GetSelection(albums) : NULL;
    const wchar_t *slash=wcsrchr(selected,L'\\');
    for(int i=0;i<count;i++){
        int row=order_rows[i];
        wchar_t *path=NULL;
        if(queue_selected)path=_wcsdup(queue_path(row));
        else if(nav_row(tracks,row) && listed)path=_wcsdup(nav_row(tracks,row));
        else if(!listed)path=_wcsdup(selected);
        else if(slash){
            wchar_t name[MAX_PATH];
            if(SendMessageW(tracks,LB_GETTEXT,row,(LPARAM)name)==LB_ERR)return 0;
            size_t prefix=(size_t)(slash-selected)+1,len=wcslen(name);
            if(prefix+len>=32768)return 0;
            path=calloc(prefix+len+1,sizeof(*path));
            if(path){wmemcpy(path,selected,prefix);wcscpy(path+prefix,name);}
        }
        if(!path)return 0;
        job.following[job.following_count++]=path;
    }
    return 1;
}
static void start_worker(void) {
    if(!job.shared && book_thread){
        status(L"Stop the audiobook or choose Audio → Output mode → WASAPI Shared.");
        return;
    }
    if(!job.shared && scene_thread){
        status(L"Stop Soundscapes or choose Audio → Output mode → WASAPI Shared to play both.");
        return;
    }
    job.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!job.stop){status(L"Cannot create playback session.");return;}
    status(job.convert ? L"Starting 96 kHz playback..." : L"Opening track and checking the selected device...");
    display_track(job.file);
    thread=CreateThread(NULL,0,play_audio,&job,0,NULL);
    if(!thread){CloseHandle(job.stop);status(L"Cannot start playback worker.");}
}
static void launch_selection(int i,const wchar_t *id,int convert){
    job.repeat_one=repeat_mode==REPEAT_ONE;wcscpy(playing_path,selected);
    wcscpy(job.device,id); wcscpy(job.file,selected);job.window=win;job.paused=0;job.convert=convert;
    job.always96=always96;
    wcscpy(job.label,outputs[i].label);
    start_worker();
}
static void play(int convert) {
    halt();
    int i=output_count?(int)output_index:-1;
    if(i<0 || !selected[0]) {status(L"Choose an output device and a track first.");return;}
    const wchar_t *id=selected_endpoint();
    if(!id || wcslen(id)>=1024){status(L"Cannot identify this device.");return;}
    job.base_index=shown_track=job.seek_fraction=0;
    queue_playing=queue_selected;
    if(!snapshot_album()){halt();status(L"Could not prepare track list.");return;}
    launch_selection(i,id,convert);
}
static void open_file(void) {
    wchar_t path[32768]=L"";
    OPENFILENAMEW o={0};o.lStructSize=sizeof(o);o.hwndOwner=win;o.lpstrFile=path;o.nMaxFile=32768;
    o.lpstrFilter=L"FLAC audio\0*.flac\0\0";o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(shield_file_picker(&o,FALSE,TRUE)){queue_selected=FALSE;album_selection=FALSE;wcscpy(selected,path);play(0);}
}
#include "folders.h"

static HWND album_info;
static void show_album_info(void) {
    if(!wcsncmp(selected,L"nav://",6)){SetWindowTextW(album_info,mp3_path(selected)?L"Server · MP3":L"Server · original FLAC");return;}
    SetWindowTextW(album_info,L"");
    if(!selected[0]){if(TreeView_GetSelection(albums) && !folder_path(TreeView_GetSelection(albums)))SetWindowTextW(album_info,L"Server · select an album to see its tracks");return;}
    HANDLE lease=NULL;
    if(!native_file_access(selected,&lease))return;
    AlbumTags tags={0};
    drflac *f=drflac_open_file_with_metadata_w(selected,album_tags,&tags,NULL);
    if(!f){if(lease)CloseHandle(lease);return;}
    wchar_t artist[512]=L"",album[512]=L"",line[1200];
    MultiByteToWideChar(CP_UTF8,0,tags.artist,-1,artist,512);
    MultiByteToWideChar(CP_UTF8,0,tags.album,-1,album,512);
    swprintf(line,1200,L"%ls%ls%ls%lsFirst track: %u-bit / %u Hz",artist,
        *artist && *album ? L" — " : L"",album,*artist || *album ? L"   ·   " : L"",f->bitsPerSample,f->sampleRate);
    drflac_close(f);if(lease)CloseHandle(lease);SetWindowTextW(album_info,line);
}
static void load_tracks(void) {
    HTREEITEM item=TreeView_GetSelection(albums);
    const wchar_t *folder=folder_path(item);
    EnableWindow(remove_button,item && !TreeView_GetParent(albums,item));
    SendMessageW(tracks,LB_RESETCONTENT,0,0);
    selected[0]=0;album_selection=FALSE;
    nav_view(item);
    if(!folder)return;
    HANDLE lease=NULL;
    if(!native_file_access(folder,&lease)){
        uintptr_t list=0;
        if(open_share(folder,win,1,1,&list)){status(L"Protected share unavailable.");return;}
        wchar_t name[MAX_PATH];int directory,rc;
        while((rc=ShieldNext(list,name,MAX_PATH,&directory))>0){
            wchar_t *ext=wcsrchr(name,L'.');
            if(!directory && ext && !_wcsicmp(ext,L".flac"))SendMessageW(tracks,LB_ADDSTRING,0,(LPARAM)name);
        }
        ShieldClose(list);
        if(rc<0){SendMessageW(tracks,LB_RESETCONTENT,0,0);status(L"Protected share disconnected.");}
        else SendMessageW(tracks,LB_SETCURSEL,0,0);
        return;
    }
    wchar_t *pattern=folder_join(folder,L"*.flac");
    if(!pattern){if(lease)CloseHandle(lease);return;}
    WIN32_FIND_DATAW ent;HANDLE h=FindFirstFileW(pattern,&ent);
    if(h!=INVALID_HANDLE_VALUE){
        do{if(!(ent.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))SendMessageW(tracks,LB_ADDSTRING,0,(LPARAM)ent.cFileName);}while(FindNextFileW(h,&ent));
        FindClose(h);
    }
    free(pattern);if(lease)CloseHandle(lease);
    SendMessageW(tracks,LB_SETCURSEL,0,0);
}
static void choose_track(void) {
    queue_selected=FALSE;
    ShowWindow(retry_button,SW_HIDE);layout_panels();
    const wchar_t *folder=folder_path(TreeView_GetSelection(albums));
    int t=(int)SendMessageW(tracks,LB_GETCURSEL,0,0);
    if(!folder){const wchar_t *song=t>=0?nav_row(tracks,t):NULL;if(song){wcscpy(selected,song);album_selection=TRUE;}return;}
    if(t<0)return;
    wchar_t name[MAX_PATH];
    SendMessageW(tracks,LB_GETTEXT,t,(LPARAM)name);
    wchar_t *path=folder_join(folder,name);
    if(path){wcscpy(selected,path);free(path);album_selection=TRUE;}
}
static void add_album(void) {
    BROWSEINFOW b={0};b.hwndOwner=win;b.lpszTitle=L"Add a music folder to MANTRA";b.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
    wchar_t path[MAX_PATH];if(!shield_folder_picker(&b,path,TRUE))return;
    HTREEITEM root=TreeView_GetRoot(albums);
    while(root && (!folder_path(root) || _wcsicmp(folder_path(root),path)))root=TreeView_GetNextSibling(albums,root);
    if(!root){
        if(RegSetKeyValueW(HKEY_CURRENT_USER,regpath,path,REG_SZ,path,(DWORD)((wcslen(path)+1)*sizeof(wchar_t)))!=ERROR_SUCCESS){
            status(L"Could not save the music folder.");return;
        }
        root=insert_folder(TVI_ROOT,path,path);
    }
    if(root){TreeView_SelectItem(albums,root);TreeView_Expand(albums,root,TVE_EXPAND);}
}
static void remove_root(void) {
    HTREEITEM root=TreeView_GetSelection(albums);
    const wchar_t *path=folder_path(root);
    if(!root || TreeView_GetParent(albums,root))return;
    if(!path){if(!nav_remove(root))status(L"Could not remove server catalog.");return;}
    LONG rc=RegDeleteKeyValueW(HKEY_CURRENT_USER,regpath,path);
    if(rc!=ERROR_SUCCESS && rc!=ERROR_FILE_NOT_FOUND){status(L"Could not remove the saved folder.");return;}
    TreeView_DeleteItem(albums,root);
    load_tracks();choose_track();show_album_info();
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
    const wchar_t *label=thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT &&
        !InterlockedCompareExchange(&job.paused,0,0) ? L"Pause" : L"Play";
    wchar_t old[12];GetWindowTextW(pause_button,old,12);
    if(wcscmp(old,label))SetWindowTextW(pause_button,label);
    lyrics_position(active && !lookup_thread && !display_pending?playing_path:L"",
                    active?display_artist:L"",active?display_album:L"",active?display_title:L"",
                    active?(unsigned)(total/rate):0,active?(unsigned)(frame*1000/rate):0,
                    active && !lookup_thread && !display_pending && *lookup_job.title && !wcscmp(lookup_job.path,playing_path));
    if(!active)return;
    listening_tick(playing_path,display_artist,job.generation,rate,frame,total,GetTickCount64());
    if(dragging)frame=total*(unsigned)SendMessageW(seek_bar,TBM_GETPOS,0,0)/10000;
    else SendMessageW(seek_bar,TBM_SETPOS,TRUE,(LPARAM)(frame*10000/total));
    show_time(frame,total,rate);
}
static void seek_current(unsigned fraction) {
    if(!thread || !IsWindowEnabled(seek_bar))return;
    listening_seek();stop_worker();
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
#include "seek_paint.h"
static LRESULT CALLBACK slider_input(HWND bar,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
    if(msg==WM_ERASEBKGND)return TRUE;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(bar,&ps);
        RECT r;GetClientRect(bar,&r);
        HDC back=CreateCompatibleDC(dc);
        HBITMAP bitmap=back?CreateCompatibleBitmap(dc,r.right,r.bottom):NULL;
        if(bitmap){
            HGDIOBJ previous=SelectObject(back,bitmap);
            paint_timeline(bar,back);
            BitBlt(dc,0,0,r.right,r.bottom,back,0,0,SRCCOPY);
            SelectObject(back,previous);DeleteObject(bitmap);
        }else paint_timeline(bar,dc);
        if(back)DeleteDC(back);
        EndPaint(bar,&ps);return 0;
    }
    if(msg==WM_PRINTCLIENT){paint_timeline(bar,(HDC)wp);return 0;}
    if(msg==TBM_SETPOS){
        /* Native partial thumb invalidation misses our differently sized handle. */
        LRESULT old=SendMessageW(bar,TBM_GETPOS,0,0);
        LRESULT result=DefSubclassProc(bar,msg,FALSE,lp);
        if(wp && old!=lp)InvalidateRect(bar,NULL,FALSE);
        return result;
    }
    if(msg==WM_SIZE || msg==WM_ENABLE || msg==WM_SETFOCUS || msg==WM_KILLFOCUS){
        LRESULT result=DefSubclassProc(bar,msg,wp,lp);
        InvalidateRect(bar,NULL,FALSE);return result;
    }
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
static void choose_queue(int row){
    const wchar_t *path=queue_path(row);
    if(!path)return;
    SendMessageW(playlist,LB_SETCURSEL,row,0);wcscpy(selected,path);
    queue_selected=TRUE;album_selection=FALSE;
}
static void select_playing_row(unsigned index,BOOL reveal){
    if(queue_playing){
        if(queue_selected || reveal)choose_queue(order_rows[index]);
    }else if(playing_folder && (reveal || (album_selection && TreeView_GetSelection(albums)==playing_folder))){
        TreeView_SelectItem(albums,playing_folder);
        SendMessageW(tracks,LB_SETCURSEL,order_rows[index],0);choose_track();
    }
}
static void play_index(unsigned index){
    stop_worker();
    job.base_index=shown_track=index;
    job.seek_fraction=0;job.paused=0;
    /* The explicit conversion retry only authorizes the original track. */
    if(wcscmp(job.file,job.following[index]))job.convert=0;
    wcscpy(job.file,job.following[index]);wcscpy(playing_path,job.file);
    select_playing_row(index,TRUE);
    start_worker();
}
static void move_track(int step,BOOL automatic){
    if(!job.following_count){
        HWND list=queue_selected?playlist:tracks;
        int row=(int)SendMessageW(list,LB_GETCURSEL,0,0);
        int count=(int)SendMessageW(list,LB_GETCOUNT,0,0);
        int target=neighbour(row,count,step,repeat_mode,0);
        if(target<0 || !(queue_selected || album_selection))return;
        if(queue_selected)choose_queue(target);
        else {SendMessageW(tracks,LB_SETCURSEL,target,0);choose_track();}
        play(0);return;
    }
    if(step>0 && shown_track+1==job.following_count && queue_playing &&
       !(automatic && repeat_mode==REPEAT_ONE) &&
       (unsigned)SendMessageW(playlist,LB_GETCOUNT,0,0)>job.following_count){
        unsigned old=job.following_count;
        unsigned count=(unsigned)SendMessageW(playlist,LB_GETCOUNT,0,0);
        stop_worker();
        int *new_rows=realloc(order_rows,count*sizeof(*order_rows));
        if(!new_rows){status(L"Could not extend playback order.");return;}
        order_rows=new_rows;
        wchar_t **new_paths=realloc(job.following,count*sizeof(*job.following));
        if(!new_paths){status(L"Could not extend playlist playback.");return;}
        job.following=new_paths;
        for(unsigned i=old;i<count;i++){
            wchar_t *copy=_wcsdup(queue_path(i));
            if(!copy){status(L"Could not prepare added tracks.");return;}
            order_rows[i]=(int)i;job.following[i]=copy;job.following_count++;
        }
        if(shuffle_on)for(unsigned i=count-1;i>old;i--){
            unsigned j=old+order_random(&seed)%(i-old+1);
            int row=order_rows[i];order_rows[i]=order_rows[j];order_rows[j]=row;
            wchar_t *path=job.following[i];job.following[i]=job.following[j];job.following[j]=path;
        }
        play_index(old);return;
    }
    int target=neighbour((int)shown_track,(int)job.following_count,step,repeat_mode,automatic);
    if(target>=0)play_index((unsigned)target);
}
static void change_mode(BOOL shuffle){
    BOOL was_one=repeat_mode==REPEAT_ONE;
    if(shuffle){
        shuffle_on=!shuffle_on;
        SetWindowTextW(shuffle_button,shuffle_on?L"Shuffle: on":L"Shuffle: off");
    }else{
        repeat_mode=(repeat_mode+1)%3;
        const wchar_t *labels[]={L"Repeat: off",L"Repeat: all",L"Repeat: one"};
        SetWindowTextW(repeat_button,labels[repeat_mode]);
    }
    if(!shuffle && !was_one && repeat_mode!=REPEAT_ONE)return;
    if(!job.following_count || !thread || WaitForSingleObject(thread,0)!=WAIT_TIMEOUT)return;
    AcquireSRWLockShared(&job.progress_lock);
    unsigned index=job.progress_total ? job.progress_track : shown_track;
    unsigned fraction=job.progress_total ? (unsigned)(job.progress_frame*10000/job.progress_total) : job.seek_fraction;
    ReleaseSRWLockShared(&job.progress_lock);
    if(index>=job.following_count)return;
    int row=order_rows[index];
    if(shuffle){
        wchar_t **by_row=calloc(job.following_count,sizeof(*by_row));
        if(!by_row){shuffle_on=!shuffle_on;SetWindowTextW(shuffle_button,shuffle_on?L"Shuffle: on":L"Shuffle: off");return;}
        stop_worker();
        for(unsigned i=0;i<job.following_count;i++)by_row[order_rows[i]]=job.following[i];
        make_order(order_rows,(int)job.following_count,row,shuffle_on,&seed);
        for(unsigned i=0;i<job.following_count;i++)job.following[i]=by_row[order_rows[i]];
        free(by_row);index=shuffle_on?0:(unsigned)row;
    }else stop_worker();
    job.repeat_one=repeat_mode==REPEAT_ONE;
    job.base_index=shown_track=index;job.seek_fraction=fraction;
    wcscpy(job.file,job.following[index]);wcscpy(playing_path,job.file);
    select_playing_row(index,FALSE);start_worker();
}
static BOOL over_playlist(POINT point){
    RECT bounds;GetWindowRect(playlist,&bounds);
    return PtInRect(&bounds,point) && WindowFromPoint(point)==playlist;
}
static void drop_flac_files(HWND host,HDROP drop){
    POINT pt;
    if(DragQueryPoint(drop,&pt)){
        ClientToScreen(host,&pt);
        if(over_playlist(pt)){
            UINT count=DragQueryFileW(drop,0xffffffff,NULL,0);
            for(UINT i=0;i<count;i++){
                UINT len=DragQueryFileW(drop,i,NULL,0);
                if(len<5 || len>=32768)continue;
                wchar_t *path=calloc(len+1,sizeof(*path));
                if(!path)break;
                if(DragQueryFileW(drop,i,path,len+1)==len && !_wcsicmp(path+len-5,L".flac")){
                    DWORD attrs=protected_share(path)?FILE_ATTRIBUTE_NORMAL:GetFileAttributesW(path);
                    if(attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_DIRECTORY))append_path(path);
                }
                free(path);
            }
            save_playlist();
        }
    }
    DragFinish(drop);
}
static void enqueue_rows(int first,int end){
    const wchar_t *folder=folder_path(TreeView_GetSelection(albums));
    if(first<0)return;
    if(!folder){for(int i=first;i<end;i++){const wchar_t *song=nav_row(tracks,i);if(song)append_path(song);}save_playlist();return;}
    for(int i=first;i<end;i++){
        wchar_t name[MAX_PATH];
        if(SendMessageW(tracks,LB_GETTEXT,i,(LPARAM)name)==LB_ERR)break;
        wchar_t *path=folder_join(folder,name);
        if(!path)break;
        int added=append_path(path);free(path);if(!added)break;
    }
    save_playlist();
}
static void named_playlist(BOOL save){
    wchar_t file[MAX_PATH]=L"";
    OPENFILENAMEW dialog={sizeof(dialog)};
    dialog.hwndOwner=win;dialog.lpstrFile=file;dialog.nMaxFile=MAX_PATH;
    dialog.lpstrFilter=L"UTF-8 playlist (*.m3u8)\0*.m3u8\0";
    dialog.lpstrDefExt=L"m3u8";
    dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!shield_file_picker(&dialog,save,FALSE))return;
    int count=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
    BOOL ok=save?write_m3u(file,count,queue_path):add_m3u(file,append_path);
    if(!save && ok)save_playlist();
    if(!save && !ok)while(SendMessageW(playlist,LB_GETCOUNT,0,0)>count)delete_queue_entry(count);
    if(!ok)MessageBoxW(win,L"Could not read or write the UTF-8 FLAC playlist.",L"MANTRA",MB_OK|MB_ICONWARNING);
}
static LRESULT CALLBACK album_mouse(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_LBUTTONDOWN){
        TVHITTESTINFO hit={0};hit.pt=(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        HTREEITEM item=TreeView_HitTest(h,&hit);
        if(item && (hit.flags&TVHT_ONITEMLABEL)){
            BOOL ctrl=(wp&MK_CONTROL)!=0;
            if(ctrl){
                if(!has_marks()){
                    HTREEITEM prior=TreeView_GetSelection(h);
                    if(prior && prior!=item)toggle_mark(h,prior);
                }
                toggle_mark(h,item);
            }else if(!is_marked(item)){
                clear_marks(h);toggle_mark(h,item);
            }
            TreeView_SelectItem(h,item);SetFocus(h);
            POINT point=hit.pt;ClientToScreen(h,&point);
            if(DragDetect(h,point)){
                if(is_marked(item)){album_drag=item;SetCapture(win);}
            }else if(!ctrl){
                clear_marks(h);toggle_mark(h,item);
            }
            return 0;
        }
    }
    return DefSubclassProc(h,msg,wp,lp);
}
#include "roulette_dialog.h"
#include "status_center.h"
#include "panels.h"
extern int rabbit_dialog_key(MSG*);
extern void open_rabbit(HWND,const wchar_t*);
extern bool rabbit_reveal_remote(const wchar_t*,const char*);
int mix_enqueue(const wchar_t **paths,int count){
    int start=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
    for(int i=0;i<count;i++)if(!append_path(paths[i])){
        while(SendMessageW(playlist,LB_GETCOUNT,0,0)>start)delete_queue_entry(start);
        return 0;
    }
    save_playlist();return 1;
}
Roulette *rabbit_library(void){
    Roulette *r=roulette_create();
    if(!r)return NULL;
    BOOL ok=nav_roulette_catalog(r);
    for(HTREEITEM h=TreeView_GetRoot(albums);ok && h;h=TreeView_GetNextSibling(albums,h)){
        const wchar_t *path=folder_path(h);if(path && !protected_share(path))ok=roulette_root(r,path);
    }
    if(!ok){roulette_free(r);return NULL;}
    return r;
}
int rabbit_reveal(const Roulette *r,int i,const wchar_t *label){
    if(*roulette_server(r,i)){
        SetWindowTextW(nav_search_box,label);
        if(!rabbit_reveal_remote(roulette_server(r,i),roulette_album_id(r,i)))return 0;
    }else{
        HTREEITEM item=album_node(roulette_path(r,i));if(!item)return 0;
        TreeView_SelectItem(albums,item);TreeView_EnsureVisible(albums,item);
    }
    HWND target=GetParent(albums);if(IsIconic(target))ShowWindow(target,SW_RESTORE);
    SetForegroundWindow(target);SetFocus(albums);return 1;
}

#include "now_actions.h"
#include "saved_layout.h"
#include "queue_view.h"
static void delete_selected_row(void){
    int row=(int)SendMessageW(playlist,LB_GETCURSEL,0,0);
    int count=delete_queue_entry(row);
    if(count==LB_ERR)return;
    save_playlist();
    if(count)choose_queue(min(row,count-1));
    else{queue_selected=FALSE;selected[0]=0;}
    if(!queue_playing)return;
    unsigned idx=shown_track;
    unsigned fraction=job.seek_fraction;
    AcquireSRWLockShared(&job.progress_lock);
    if(job.progress_total){
        idx=job.progress_track;
        fraction=(unsigned)(job.progress_frame*10000/job.progress_total);
    }
    ReleaseSRWLockShared(&job.progress_lock);
    unsigned deleted=0;
    while(deleted<job.following_count && order_rows[deleted]!=row)deleted++;
    if(deleted==job.following_count)return; /* Newly appended row beyond the snapshot. */
    BOOL running=thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT;
    if(!running || !count){halt();return;}
    stop_worker();
    free(job.following[deleted]);
    for(unsigned i=deleted+1;i<job.following_count;i++){
        job.following[i-1]=job.following[i];order_rows[i-1]=order_rows[i];
    }
    job.following_count--;
    for(unsigned i=0;i<job.following_count;i++)if(order_rows[i]>row)order_rows[i]--;
    if(idx==deleted){fraction=0;job.convert=0;}
    if(idx>deleted)idx--;
    if(idx>=job.following_count){
        if((int)job.following_count<count){choose_queue((int)job.following_count);play(0);}
        else if(repeat_mode==REPEAT_ALL && job.following_count)play_index(0);
        else{halt();status(L"Playlist finished.");}
        return;
    }
    job.base_index=shown_track=idx;job.seek_fraction=fraction;
    wcscpy(job.file,job.following[idx]);wcscpy(playing_path,job.file);
    start_worker();
}
static LRESULT CALLBACK queue_keys(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_KEYDOWN && wp==VK_DELETE){if(!(lp&(1L<<30)))delete_selected_row();return 0;}
    return DefSubclassProc(h,msg,wp,lp);
}
#include "saved_tuning.h"
#include "skin_menu.h"
static void update_volume(void){
    int level=(int)SendMessageW(volume_bar,TBM_GETPOS,0,0);
    InterlockedExchange(&job.volume,level);
    wchar_t caption[32];swprintf(caption,32,L"Volume  %d%%",level);
    SetWindowTextW(volume_label,caption);
}
// The selected main view is local appearance state, not a new player.
static unsigned current_temple_skin=TEMPLE_SKIN_GOLD;
static void select_temple_view(BOOL enabled,unsigned requested){
    if(enabled){
        if(!temple_skin_valid(requested))requested=TEMPLE_SKIN_GOLD;
        if(!temple_open(win,requested))return;
        current_temple_skin=requested;
        DWORD selected=requested;
        RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"GoldenTempleSkin",REG_DWORD,&selected,sizeof(selected));
    }
    else{
        temple_close();
        HWND first=GetDlgItem(win,MENU_FIRST);
        if(first)SetFocus(first);
    }
    DWORD value=enabled!=FALSE;
    RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"GoldenTempleMain",REG_DWORD,&value,sizeof(value));
    CheckMenuRadioItem(temple_skin_menu,GOLDEN_TEMPLE,TEMPLE_ASTRAL,
                        enabled?temple_skin_commands[current_temple_skin]:GOLDEN_TEMPLE_CLASSIC,MF_BYCOMMAND);
}
// Read and command the existing player from the native UI Beaking window,
// on the main GUI thread only. No file paths or URLs enter the renderer.
void temple_playback(TemplePlayback *out){
    memset(out,0,sizeof(*out));
    out->volume=(unsigned)InterlockedCompareExchange(&job.volume,0,0);
    BOOL live=thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT;
    out->playing=live && !InterlockedCompareExchange(&job.paused,0,0);
    wcsncpy(out->title,display_title[0]?display_title:L"No track selected",255);
    wcsncpy(out->artist,display_artist,255);
    {
        AcquireSRWLockShared(&job.progress_lock);
        if(live && job.progress_total && job.progress_rate && job.progress_track==shown_track){
            ULONGLONG frame=min(job.progress_frame,job.progress_total);
            out->fraction=(unsigned)((double)frame/job.progress_total*10000.);
            out->elapsed_seconds=(unsigned)min((ULONGLONG)UINT_MAX,frame/job.progress_rate);
            out->duration_seconds=(unsigned)min((ULONGLONG)UINT_MAX,job.progress_total/job.progress_rate);
            out->seekable=IsWindowEnabled(seek_bar);
        }
        ReleaseSRWLockShared(&job.progress_lock);
    }
}
void temple_command(unsigned command,unsigned value){
    if(!win || !IsWindow(win))return;
    switch(command){
    case TEMPLE_COMMAND_PREV:SendMessageW(win,WM_COMMAND,PREVIOUS,0);break;
    case TEMPLE_COMMAND_PLAY:SendMessageW(win,WM_COMMAND,PLAY,0);break;
    case TEMPLE_COMMAND_NEXT:SendMessageW(win,WM_COMMAND,NEXT,0);break;
    case TEMPLE_COMMAND_VOLUME:
        SendMessageW(volume_bar,TBM_SETPOS,TRUE,min(value,100));update_volume();break;
    case TEMPLE_COMMAND_SEEK:if(IsWindowEnabled(seek_bar))seek_current(min(value,10000));break;
    case TEMPLE_COMMAND_LIBRARY:select_temple_view(FALSE,current_temple_skin);break;
    case TEMPLE_COMMAND_ROULETTE:SendMessageW(win,WM_COMMAND,ROULETTE,0);break;
    case TEMPLE_COMMAND_NEXT_SKIN:select_temple_view(TRUE,temple_skin_next(current_temple_skin));break;
    }
}
static void init_ui(void){
    font=CreateFontW(-16,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    heading=CreateFontW(-30,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    skin_init();dark=CreateSolidBrush(SKIN_BG);panel=CreateSolidBrush(SKIN_PANEL);
    job.tuning=read_tuning_preference();
    front_plate=control(L"STATIC",L"MANTRA",SS_NOTIFY,0,185,2,460,55);
    SetWindowSubclass(front_plate,face_window,1,0);
    brand_font=CreateFontW(-21,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Georgia");
    lcd_font=CreateFontW(-15,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
    control(L"BUTTON",L"Add folder...",WS_TABSTOP,ALBUM_ADD,165,105,95,34);
    remove_button=control(L"BUTTON",L"Remove",WS_TABSTOP,REMOVE_ROOT,266,105,79,34);
    control(L"STATIC",L"Music folders",0,0,20,157,295,22);
    control(L"STATIC",L"Playlist",0,0,700,157,250,22);
    control(L"STATIC",L"Tracks",0,0,355,157,325,22);
    DWORD liststyle=LBS_NOTIFY|LBS_SORT|WS_VSCROLL|WS_TABSTOP|WS_BORDER|LBS_NOINTEGRALHEIGHT;
    nav_search_box=control(L"EDIT",L"",WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL,NAV_SEARCH,20,184,320,24);
    SendMessageW(nav_search_box,EM_SETCUEBANNER,TRUE,(LPARAM)L"Search server artist / album");
    SendMessageW(nav_search_box,EM_SETLIMITTEXT,256,0);
    albums=control(WC_TREEVIEWW,L"Music folders",TVS_HASLINES|TVS_HASBUTTONS|TVS_LINESATROOT|TVS_SHOWSELALWAYS|WS_TABSTOP|WS_BORDER,ALBUMS,20,212,320,112);
    SetWindowSubclass(albums,album_mouse,1,0);
    TreeView_SetBkColor(albums,SKIN_PANEL);TreeView_SetTextColor(albums,SKIN_INK);
    tracks=control(L"LISTBOX",L"",liststyle|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS,TRACKS,355,184,325,140);
    playlist=control(L"LISTBOX",L"Playlist",(liststyle & ~LBS_SORT)|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS,PLAYLIST,700,184,250,140);
    control(L"BUTTON",L"Clear playlist",WS_TABSTOP,CLEAR_LIST,705,105,125,34);
    SetWindowSubclass(playlist,queue_keys,1,0);
    restore_playlist();DragAcceptFiles(win,TRUE);
    track_drag_msg=RegisterWindowMessageW(DRAGLISTMSGSTRING);
    MakeDragList(tracks);
    previous_button=control(L"BUTTON",L"Previous",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,PREVIOUS,20,399,106,36);
    pause_button=control(L"BUTTON",L"Play",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,PLAY,132,399,96,36);
    control(L"BUTTON",L"Stop",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,STOP,234,399,86,36);
    control(L"BUTTON",L"Album Roulette",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,ROULETTE,659,399,56,36);
    next_button=control(L"BUTTON",L"Next",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,NEXT,326,399,86,36);
    shuffle_button=control(L"BUTTON",L"Shuffle: off",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,SHUFFLE,430,399,108,36);
    repeat_button=control(L"BUTTON",L"Repeat: off",WS_TABSTOP|WS_CLIPSIBLINGS|BS_OWNERDRAW,REPEAT,544,399,111,36);
    retry_button=control(L"BUTTON",L"Play at 96 kHz",WS_TABSTOP,RETRY96,665,399,150,36);
    ShowWindow(retry_button,SW_HIDE);layout_panels();
    seek_bar=control(TRACKBAR_CLASSW,L"Playback position",WS_TABSTOP|TBS_NOTICKS|TBS_NOTHUMB,0,20,354,515,39);
    time_label=control(L"STATIC",L"--:-- / --:--",SS_RIGHT,0,540,359,140,24);
    SendMessageW(seek_bar,TBM_SETRANGEMAX,FALSE,10000);
    SendMessageW(seek_bar,TBM_SETLINESIZE,0,100);
    SetWindowSubclass(seek_bar,slider_input,1,0);
    EnableWindow(seek_bar,FALSE);SetTimer(win,1,120,NULL);
    signal=control(L"STATIC",L"Choose a track to see its Signal Path.",SS_CENTER,0,20,505,660,110);
    album_info=control(L"STATIC",L"",SS_ENDELLIPSIS,0,20,328,660,22);
    DWORD volume=100,bytes=sizeof(volume);
    if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"Volume",RRF_RT_REG_DWORD,NULL,&volume,&bytes)!=ERROR_SUCCESS || volume>100)volume=100;
    job.volume=(LONG)volume;
    volume_label=control(L"STATIC",L"",SS_CENTER,0,14,396,155,18);
    volume_bar=control(TRACKBAR_CLASSW,L"Player volume",WS_TABSTOP|TBS_NOTICKS,0,14,397,155,23);
    SendMessageW(volume_bar,TBM_SETRANGE,FALSE,MAKELPARAM(0,100));
    SendMessageW(volume_bar,TBM_SETPOS,TRUE,volume);
    update_volume();
    add_transport_tips();
    HKEY key;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,regpath,0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS){
        for(DWORD i=0;;i++){
            wchar_t path[MAX_PATH];DWORD chars=MAX_PATH;
            LONG rc=RegEnumValueW(key,i,path,&chars,NULL,NULL,NULL,NULL);
            if(rc==ERROR_NO_MORE_ITEMS)break;
            if(rc==ERROR_SUCCESS)insert_folder(TVI_ROOT,path,path);
            else if(rc!=ERROR_MORE_DATA)break;
        }
        RegCloseKey(key);
    }
    TreeView_SelectItem(albums,TreeView_GetRoot(albums));load_tracks();choose_track();
    nav_load(albums);
    listening_open();
    init_window_menu();list_devices();ShowWindow(signal,SW_HIDE);layout_panels();
}
/* Redraw the client strip after Windows commits the new position. Limit
   synchronous painting to its headings while the user is dragging. */
static void refresh_menu_strip(HWND h){
    HWND first=GetDlgItem(h,MENU_FIRST);
    if(!first || IsIconic(h))return;
    RECT row,client;
    GetWindowRect(first,&row);
    MapWindowPoints(NULL,h,(POINT*)&row,2);
    GetClientRect(h,&client);
    row.left=0;row.right=client.right;
    RedrawWindow(h,&row,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}
static ULONGLONG web_shutdown_deadline;
static LRESULT CALLBACK wnd(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(track_drag_msg && msg==track_drag_msg){
        DRAGLISTINFO *d=(DRAGLISTINFO*)lp;
        switch(d->uNotification){
        case DL_BEGINDRAG:drag_row=LBItemFromPt(tracks,d->ptCursor,FALSE);return drag_row>=0;
        case DL_DRAGGING:return over_playlist(d->ptCursor)?DL_COPYCURSOR:DL_STOPCURSOR;
        case DL_DROPPED:if(over_playlist(d->ptCursor))enqueue_rows(drag_row,drag_row+1);drag_row=-1;return 0;
        case DL_CANCELDRAG:drag_row=-1;return 0;
        }
    }
    switch(msg){
    case WM_GETMINMAXINFO:{
        RECT min={0,0,860,floats[0] && floats[1]?210:605};AdjustWindowRect(&min,WS_OVERLAPPEDWINDOW,FALSE);
        ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){min.right-min.left,min.bottom-min.top};return 0;
    }
    case WM_WINDOWPOSCHANGED:if(win==h)move_attached(MAIN_PANEL);break;
    case WM_MOVE:
        if(heading_menu_open)EndMenu();
        refresh_menu_strip(h);break;
    case WM_EXITSIZEMOVE:
        RedrawWindow(h,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);return 0;
    case WM_SIZE:if(wp!=SIZE_MINIMIZED){layout_panels();refresh_menu_strip(h);}temple_resize(h);return 0;
    case WM_SETCURSOR:if((HWND)wp==win && LOWORD(lp)==HTCLIENT){
        POINT pt;GetCursorPos(&pt);ScreenToClient(win,&pt);
        if(divider_at(pt.x,pt.y)){SetCursor(LoadCursorW(NULL,IDC_SIZEWE));return TRUE;}
    }break;
    case WM_LBUTTONDOWN:split_drag=divider_at(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));if(split_drag)SetCapture(win);break;
    case WM_MOUSEMOVE:
        if(split_drag){RECT r;GetClientRect(win,&r);int v=1000*GET_X_LPARAM(lp)/r.right;
            if(split_drag==1)split1=clamp_panel(v,140000/r.right,split2-145000/r.right);
            else split2=clamp_panel(v,split1+145000/r.right,1000-155000/r.right);
            layout_panels();return 0;}
        if(album_drag){POINT pt;GetCursorPos(&pt);SetCursor(LoadCursorW(NULL,over_playlist(pt)?IDC_HAND:IDC_NO));return 0;}
        break;
    case WM_LBUTTONUP:
        if(album_drag){POINT pt;GetCursorPos(&pt);if(over_playlist(pt)){int before=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);if(drop_albums(albums,album_drag,append_path))save_playlist();else{while(SendMessageW(playlist,LB_GETCOUNT,0,0)>before)delete_queue_entry(before);status(L"Could not add the selected albums.");}}}
        if(split_drag || album_drag)ReleaseCapture();
        break;
    case WM_CAPTURECHANGED:album_drag=FALSE;split_drag=0;break;
    case WM_CANCELMODE:if(GetCapture()==win)ReleaseCapture();break;
    case WM_APP+27:skin_cover_done((unsigned)wp,(int)lp);return 0;
    case WM_CREATE:win=h;egg_registered(WTSRegisterSessionNotification(h,NOTIFY_FOR_THIS_SESSION));init_ui();EnumChildWindows(win,theme_child,0);return 0;
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:{
        HDC dc=(HDC)wp;BOOL box=msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORLISTBOX || (HWND)lp==signal;
        SetTextColor(dc,SKIN_INK);SetBkColor(dc,box?SKIN_PANEL:SKIN_BG);return (LRESULT)(box?panel:dark);}
    case WM_ERASEBKGND:{RECT r;GetClientRect(h,&r);FillRect((HDC)wp,&r,dark);return 1;}
    case WM_ENDSESSION:
        if(wp){egg_tick(TRUE);book_stop();}
        return 0;
    case WM_WTSSESSION_CHANGE:
        if(wp==WTS_SESSION_LOCK || wp==WTS_CONSOLE_DISCONNECT || wp==WTS_REMOTE_DISCONNECT)egg_tick(TRUE);
        return 0;
    case WM_TIMER:{
        if(wp==AMBIENT_TIMER){ambient_tick();return 0;}
        if(wp==1 && !ambient_running)ambient_tick();
        egg_tick(FALSE);
        if(web_shutdown_deadline){
            if(wp==4 && (!local_web_tickets || GetTickCount64()>=web_shutdown_deadline)){
                KillTimer(h,4);DestroyWindow(h);
            }
            return 0;
        }
        if(wp==3){wchar_t query[257];KillTimer(win,3);GetWindowTextW(nav_search_box,query,257);nav_search(query);return 0;}
        refresh_network_indicator();
        static int last_cache=-1;
        int percent=cache_percent();
        if(percent!=last_cache){last_cache=percent;InvalidateRect(seek_bar,NULL,FALSE);}
        nav_fill_tick();
        if(nav_poll(tracks,album_info) && !queue_selected)choose_track();
        int before=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
        int result=finish_drop(append_path);
        if(result>0)save_playlist();
        if(result<0){while(SendMessageW(playlist,LB_GETCOUNT,0,0)>before)delete_queue_entry(before);status(L"Album drop failed. Check server login and FLAC availability.");}
        poll_track_display();refresh_position();refresh_queue_info();tick_lights();tick_record();return 0;
    }
    case WM_HSCROLL:
        if((HWND)lp==volume_bar){update_volume();return 0;}
        if((HWND)lp==seek_bar && LOWORD(wp)!=TB_ENDTRACK)
            seek_current((unsigned)SendMessageW(seek_bar,TBM_GETPOS,0,0));
        return 0;
    case WM_DROPFILES:drop_flac_files(win,(HDROP)wp);return 0;
    case WM_MEASUREITEM:if((wp==PLAYLIST || wp==TRACKS)){((MEASUREITEMSTRUCT*)lp)->itemHeight=22;return TRUE;}break;
    case WM_DRAWITEM:{
        if(wp==TRACKS){draw_track_row((DRAWITEMSTRUCT*)lp);return TRUE;}
        if(wp==PLAYLIST){draw_queue_entry((DRAWITEMSTRUCT*)lp);return TRUE;}
        DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
        if(d->CtlType!=ODT_BUTTON)break;
        if(wp>=MENU_FIRST && wp<MENU_LIMIT){
            int saved=SaveDC(d->hDC);
            wchar_t label[48];GetWindowTextW(d->hwndItem,label,48);
            RECT r=d->rcItem;face_rect(d->hDC,r,SKIN_BG);
            if(d->itemState&(ODS_SELECTED|ODS_FOCUS))face_rect(d->hDC,(RECT){4,r.bottom-2,r.right-4,r.bottom},faces[face_id].edge);
            face_text(d->hDC,r,font,SKIN_INK,label);
            if(d->itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(d->hDC,&r);}
            RestoreDC(d->hDC,saved);
            return TRUE;
        }
        BOOL accent=d->CtlID==PLAY || (d->CtlID==SHUFFLE && shuffle_on) || (d->CtlID==REPEAT && repeat_mode!=REPEAT_OFF);
        HDC dc=d->hDC;RECT r=d->rcItem;
        SetDCBrushColor(dc,(d->itemState&ODS_SELECTED)?skin_color(skin.button,56,95,RGB(116,76,57)):accent?skin_color(skin.button,62,104,RGB(151,87,58)):skin_color(skin.button,42,72,RGB(64,55,50)));
        FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
        UINT edge=(d->itemState&ODS_SELECTED)?EDGE_SUNKEN:EDGE_RAISED;
        DrawEdge(dc,&r,edge,BF_RECT|BF_SOFT);
        if(accent)face_rect(dc,(RECT){r.left+6,r.bottom-5,r.right-6,r.bottom-3},faces[face_id].edge);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,242,224));
        int pressed=(d->itemState&ODS_SELECTED)?1:0;
        transport_icon(dc,d->CtlID,(r.left+r.right)/2+pressed,(r.top+r.bottom)/2+pressed,RGB(255,242,224));
        if(d->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
        return TRUE;
    }
    case WM_NOTIFY:{
        NMHDR *note=(NMHDR*)lp;
        if(note->code==TTN_GETDISPINFOW){
            NMTTDISPINFOW *tip=(NMTTDISPINFOW*)lp;
            GetWindowTextW((HWND)note->idFrom,tip->szText,80);tip->lpszText=tip->szText;return 0;
        }
        if(note->hwndFrom==albums){
            NMTREEVIEWW *tree=(NMTREEVIEWW*)lp;
            switch(note->code){
            case NM_CUSTOMDRAW:{
                NMTVCUSTOMDRAW *draw=(NMTVCUSTOMDRAW*)lp;
                if(draw->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
                if(draw->nmcd.dwDrawStage==CDDS_ITEMPREPAINT && is_marked((HTREEITEM)draw->nmcd.dwItemSpec)){
                    draw->nmcd.uItemState&=~(CDIS_SELECTED|CDIS_HOT);
                    draw->clrTextBk=RGB(170,35,54);draw->clrText=RGB(255,255,255);
                    return CDRF_NOTIFYPOSTPAINT;
                }
                if(draw->nmcd.dwDrawStage==CDDS_ITEMPOSTPAINT){
                    HTREEITEM item=(HTREEITEM)draw->nmcd.dwItemSpec;RECT r;
                    wchar_t label[2048];TVITEMW t={0};
                    t.mask=TVIF_TEXT;t.hItem=item;t.pszText=label;t.cchTextMax=2048;
                    if(TreeView_GetItemRect(albums,item,&r,TRUE) && TreeView_GetItem(albums,&t)){
                        HDC dc=draw->nmcd.hdc;int saved=SaveDC(dc);
                        SetBkColor(dc,RGB(170,35,54));ExtTextOutW(dc,0,0,ETO_OPAQUE,&r,NULL,0,NULL);
                        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));r.left+=2;
                        DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
                        RestoreDC(dc,saved);
                    }
                }
                return CDRF_DODEFAULT;
            }
            case TVN_BEGINDRAGW:
                TreeView_SelectItem(albums,tree->itemNew.hItem);
                if(SendMessageW(tracks,LB_GETCOUNT,0,0)>0){album_drag=tree->itemNew.hItem;SetCapture(win);}
                break;
            case TVN_DELETEITEMW:forget_mark(tree->itemOld.hItem);if(playing_folder==tree->itemOld.hItem)playing_folder=NULL;free((void*)tree->itemOld.lParam);break;
            case TVN_ITEMEXPANDINGW:if(tree->action==TVE_EXPAND && !nav_expand(tree->itemNew.hItem))expand_folder(tree->itemNew.hItem);break;
            case TVN_SELCHANGEDW:load_tracks();choose_track();show_album_info();break;
            }
        }
        break;
    }
    case WM_SHIELD_RESULT:
        if(probe_thread){WaitForSingleObject(probe_thread,INFINITE);CloseHandle(probe_thread);probe_thread=NULL;MessageBoxW(h,probe_data.result,L"Selected adapter test",MB_OK);}
        return 0;
    case WM_COMMAND:
        if(!lp && save_adapter_command(h,LOWORD(wp)))return 0;
        if(LOWORD(wp)>=AMBIENT_OFF && LOWORD(wp)<=AMBIENT_VIVID){
            ambient_mode=LOWORD(wp)-AMBIENT_OFF;
            RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"AmbientSpectrum",REG_DWORD,&ambient_mode,sizeof(ambient_mode));
            CheckMenuRadioItem(ambient_menu,AMBIENT_OFF,AMBIENT_VIVID,LOWORD(wp),MF_BYCOMMAND);
            ambient_tick();InvalidateRect(front_plate,NULL,FALSE);return 0;
        }
        if(LOWORD(wp)>=SKIN_ROLL && LOWORD(wp)<=SKIN_DEFAULT){skin_command(LOWORD(wp));return 0;}
        UINT cmd=LOWORD(wp);
        if(!lp && cmd>=OUTPUT_BASE && cmd-OUTPUT_BASE<output_count){
            if(output_index!=cmd-OUTPUT_BASE){book_stop();scene_stop();halt();output_index=cmd-OUTPUT_BASE;load_output_policy();
                const wchar_t *id=selected_endpoint();
                RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"OutputDevice",REG_SZ,id,(wcslen(id)+1)*sizeof(*id));
                CheckMenuRadioItem(output_menu,OUTPUT_BASE,OUTPUT_BASE+output_count-1,cmd,MF_BYCOMMAND);
                status(L"Output changed. Press Play to open a new session.");}
            return 0;
        }
        if(cmd>=MENU_FIRST && cmd<MENU_LIMIT){
            RECT r;GetWindowRect(GetDlgItem(win,cmd),&r);
            heading_menu_open=TRUE;
            HMENU popup=GetSubMenu(player_menu,cmd-MENU_FIRST);
            status_menu_visible=popup==center_menu;
            if(status_menu_visible)populate_status_center();
            TrackPopupMenuEx(popup,TPM_LEFTALIGN|TPM_RIGHTBUTTON,r.left,r.bottom,win,NULL);
            status_menu_visible=FALSE;heading_menu_open=FALSE;
            return 0;
        }
        switch(LOWORD(wp)){
        case OPEN_EQ:DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(4900),h,eq_dialog,0);return 0;
        case MODE_SHARED:case MODE_EXCLUSIVE:{
            DWORD shared=cmd==MODE_SHARED;
            if((int)shared==job.shared)return 0;
            halt();job.shared=shared;
            CheckMenuRadioItem(mode_menu,MODE_EXCLUSIVE,MODE_SHARED,cmd,MF_BYCOMMAND);
            load_output_policy();
            if(RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"SharedOutput",REG_DWORD,&shared,sizeof(shared))!=ERROR_SUCCESS)
                status(L"Mode changed for this session. Could not save preference.");
            else status(L"Output mode changed. Press Play to resume.");
            return 0;
        }
        case STATUS_PROBE:start_probe(h);return 0;
        case RABBIT:open_rabbit(win,display_artist);return 0;
        case SOUNDSCAPES:open_scene(win);return 0;
        case AUDIOBOOKS:open_book(win);return 0;
        case LYRICS:open_lyrics(win);return 0;
        case ABOUT_MANTRA:
            MessageBoxW(win,L"MANTRA · Windows x64\nPreview build " MANTRA_BUILD L"\n\nExplore. Discover. Immerse.",L"About MANTRA",MB_OK|MB_ICONINFORMATION);
            return 0;
        case SHOW_SIGNAL_PATH:{
            show_path=!show_path;DWORD value=show_path;
            RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"ShowSignalPath",REG_DWORD,&value,sizeof(value));
            CheckMenuItem(audio_menu,SHOW_SIGNAL_PATH,MF_BYCOMMAND|(show_path?MF_CHECKED:0));
            if(detail_status){wchar_t text[1400];GetWindowTextW(signal,text,1400);status(text);}
            break;
        }
        case ID_OPEN_FLAC:open_file();break;
        case ALBUM_ADD:add_album();break;
        case EXPORT_PLAYLIST:forge_playlist(h,(int)SendMessageW(playlist,LB_GETCOUNT,0,0),queue_path);break;
        case SAVE_NAMED:case ADD_NAMED:named_playlist(LOWORD(wp)==SAVE_NAMED);break;
        case EGG_MENU:egg_panel(h);return 0;
        case NAVIDROME:case AMPACHE:server_dialog(win,LOWORD(wp)==AMPACHE);break;
        case NAV_SEARCH:if(HIWORD(wp)==EN_CHANGE)SetTimer(win,3,200,NULL);break;
        case ALWAYS96:{
            BOOL checked=!always96;
            if(!save_output_policy(checked)){
                load_output_policy();status(L"Could not save this device preference.");
            }else {
                load_output_policy();if(checked && IsWindowVisible(retry_button) && wcscmp(job.file,selected)==0)play(1);
            }
        }break;
        case RETRY96:if(HIWORD(wp)==BN_CLICKED && IsWindowVisible(retry_button) && wcscmp(job.file,selected)==0)play(1);break;
        case ARRANGE_WINDOWS:arrange_listening_windows();break;
        case FLOAT_LIBRARY:if(floats[LIBRARY_PANEL] && IsIconic(floats[LIBRARY_PANEL]))ShowWindow(floats[LIBRARY_PANEL],SW_RESTORE);else toggle_float(LIBRARY_PANEL);break;
        case FLOAT_QUEUE:if(floats[QUEUE_PANEL] && IsIconic(floats[QUEUE_PANEL]))ShowWindow(floats[QUEUE_PANEL],SW_RESTORE);else toggle_float(QUEUE_PANEL);break;
        case CACHE_SETTINGS:cache_settings(win);break;
        case VISUALIZER:open_visual(win);break;
        case GOLDEN_TEMPLE:select_temple_view(TRUE,TEMPLE_SKIN_GOLD);break;
        case TEMPLE_GROVE:select_temple_view(TRUE,TEMPLE_SKIN_GROVE);break;
        case TEMPLE_CRYPT:select_temple_view(TRUE,TEMPLE_SKIN_CRYPT);break;
        case TEMPLE_ASTRAL:select_temple_view(TRUE,TEMPLE_SKIN_ASTRAL);break;
        case GOLDEN_TEMPLE_CLASSIC:select_temple_view(FALSE,current_temple_skin);break;
        case ROULETTE:open_roulette();break;
        case TUNE440:case TUNE432:{
            DWORD hz=LOWORD(wp)==TUNE432?432:440;
            CheckMenuRadioItem(tuning_menu,TUNE440,TUNE432,LOWORD(wp),MF_BYCOMMAND);
            InterlockedExchange(&job.tuning,hz);
            if(!save_tuning_preference(hz))status(L"Tuning changed for this session. Windows could not save it.");
        }break;
        case PREVIOUS:move_track(-1,FALSE);break;
        case NEXT:move_track(1,FALSE);break;
        case SHUFFLE:change_mode(TRUE);break;
        case REPEAT:change_mode(FALSE);break;
        case PLAY:
            if(thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT){
                LONG paused=!InterlockedCompareExchange(&job.paused,0,0);
                InterlockedExchange(&job.paused,paused);
                SetWindowTextW(pause_button,paused?L"Play":L"Pause");
            }else play(0);
            break;
        case STOP:halt();status(L"Stopped. Output released.");break;
        case REFRESH:book_stop();scene_stop();halt();list_devices();status(L"Choose an output device.");break;
        case PLAYLIST:
            if(HIWORD(wp)==LBN_SELCHANGE || HIWORD(wp)==LBN_DBLCLK || HIWORD(wp)==LBN_SETFOCUS){
                choose_queue((int)SendMessageW(playlist,LB_GETCURSEL,0,0));
                if(HIWORD(wp)==LBN_DBLCLK)play(0);
            }break;
        case CLEAR_LIST:
            cancel_drops();
            if(queue_playing){halt();status(L"Playlist stopped.");}
            if(queue_selected){queue_selected=FALSE;selected[0]=0;choose_track();}
            free_playlist();save_playlist();break;
        case REMOVE_ROOT:remove_root();break;
        case TRACKS:{
            /* Moving focus to Retry must leave that button available for the click. */
            enum TrackAction action=track_action(HIWORD(wp));
            if(action!=TRACK_IGNORE) choose_track();
            if(action==TRACK_PLAY) play(0);
            break;
        }
        }return 0;
    case WM_OFFER_96:
        if(wp==job.generation && wcscmp(selected,job.file)==0){ShowWindow(retry_button,SW_SHOW);layout_panels();}
        return 0;
    case WM_ALBUM_POSITION:
        if(wp==job.generation && (unsigned)lp<job.following_count){
            shown_track=(unsigned)lp;
            if(dragging){dragging=FALSE;ReleaseCapture();}
            select_playing_row(shown_track,FALSE);
            wcscpy(playing_path,job.following[shown_track]);display_track(playing_path);skin_playing(playing_path);
        }
        return 0;
    case WM_TRACK_ENDED:
        if(wp==job.generation)move_track(1,TRUE);
        return 0;
    case WM_AUDIO:{Notice *n=(Notice*)lp;if(n->generation==job.generation){status(n->text);if(detail_status)skin_playing(playing_path);}free(n);return 0;}
    case WM_CLOSE:{
        if(web_shutdown_deadline)return 0;
        // Final linked-book checkpoint before the normal shutdown vault lock.
        // Workstation lock still revokes credentials immediately.
        book_stop();
        egg_tick(TRUE);
        DWORD level=job.volume;
        RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"Volume",REG_DWORD,&level,sizeof(level));
        temple_close(); // restore windowed placement before saving it
        save_layout();
        for(int g=0;g<PANEL_COUNT;g++)if(floats[g])toggle_float(g);
        if(book_window)DestroyWindow(book_window);
        if(scene_window)DestroyWindow(scene_window);
        close_visual_for_shield();close_lyrics_for_shield();
        if(local_web_tickets && SetTimer(h,4,50,NULL)){
            // Keep the original STA pump and its owner window alive for the
            // runtime exit notification. A timeout never clears a ticket.
            web_shutdown_deadline=GetTickCount64()+15000;
            halt();EnableWindow(h,FALSE);ShowWindow(h,SW_HIDE);
        }else DestroyWindow(h);
        return 0;
    }
    case WM_DESTROY:temple_close();hearing_shutdown();egg_tick(TRUE);WTSUnRegisterSessionNotification(h);forge_close();if(player_menu){DestroyMenu(player_menu);player_menu=NULL;}free_status_center();if(roulette_window)DestroyWindow(roulette_window);halt();free_playlist();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR cmd,int show){
    egg_init();
    extern int verify_tunnel_https(const wchar_t *,BOOL);
    if(!wcscmp(cmd,L"--verify-gateway"))return verify_tunnel_https(L"mantra-nas.invalid",TRUE);
    if(!wcsncmp(cmd,L"--verify-https ",15)){
        int argc=0,result=64;
        wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        if(argv && argc==3){
            const wchar_t *host=argv[2];
            if(!wcscmp(host,L"mantra-nas.invalid") || !wcscmp(host,L"fd37:97c3::78") || !wcscmp(host,L"192.0.2.79"))
                result=verify_tunnel_https(host,FALSE);
        }
        LocalFree(argv);return result;
    }
    if(!wcsncmp(cmd,L"--verify-local-flac ",20)){
        extern int verify_local_flac(const wchar_t*);
        int argc=0;wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        int result=argv && argc==3?verify_local_flac(argv[2]):1;
        LocalFree(argv);return result;
    }
    if(!wcsncmp(cmd,L"--verify-share ",15)){
        int argc=0;wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        int result=1;
        BOOL hold=argv && argc==5 && !wcscmp(argv[4],L"hold");
        BOOL prompt=argv && argc==5 && !wcscmp(argv[4],L"prompt");
        if(argv && argc==5 && !wcscmp(argv[4],L"drop")){
            extern int verify_album_files(const wchar_t*,const wchar_t*);
            result=verify_album_files(argv[2],argv[3]);
        }else if(argv && (argc==4 || hold || prompt)){
            uintptr_t list=0;
            DWORD error=open_share(argv[2],NULL,1,prompt,&list);
            if(error)fwprintf(stderr,L"Protected enumeration returned %lu\n",error);
            if(!error && shield_state()!=STATUS_VERIFIED){
                ShieldClose(list);
                fwprintf(stderr,L"Live protected directory connection could not be verified\n");
                LocalFree(argv);return 2;
            }
            if(!error){
                wchar_t name[MAX_PATH];int directory;
                while(ShieldNext(list,name,MAX_PATH,&directory)>0){
                    if(!directory && !_wcsicmp(name,argv[3])){
                        wchar_t *file=folder_join(argv[2],name);
                        extern int verify_share_pcm(const wchar_t*,BOOL);
                        if(file){result=verify_share_pcm(file,hold);free(file);}
                        break;
                    }
                }
                ShieldClose(list);
                if(shield_state()==STATUS_VERIFIED){
                    fwprintf(stderr,L"Verified indicator persisted after final socket closed\n");
                    result=2;
                }
            }
        }
        LocalFree(argv);return result;
    }
    seed=GetTickCount()|1;
    (void)previous;(void)cmd;SetProcessDPIAware();
    if(FAILED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED)))return 1;
    INITCOMMONCONTROLSEX controls={sizeof(controls),ICC_BAR_CLASSES|ICC_TREEVIEW_CLASSES};
    if(!InitCommonControlsEx(&controls))return 1;
    WNDCLASSW c={0};c.lpfnWndProc=wnd;c.hInstance=instance;c.lpszClassName=L"MantraPhaseOne";
    c.hCursor=LoadCursorW(NULL,IDC_ARROW);c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));RegisterClassW(&c);
    DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
    RECT r={0,0,1000,660};AdjustWindowRect(&r,style,FALSE);
    HWND h=CreateWindowW(c.lpszClassName,L"MANTRA   /   Local listening preview " MANTRA_BUILD,style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,instance,NULL);
    if(!h){CoUninitialize();return 1;} quiet_frame(h);ShowWindow(h,show);restore_layout();
    DWORD temple_skin_id=0,skin_bytes=sizeof(temple_skin_id);
    if(RegGetValueW(HKEY_CURRENT_USER,skin_key,L"GoldenTempleSkin",RRF_RT_REG_DWORD,NULL,&temple_skin_id,&skin_bytes)==ERROR_SUCCESS &&
       temple_skin_valid(temple_skin_id))current_temple_skin=temple_skin_id;
    DWORD temple_main=0,temple_bytes=sizeof(temple_main);
    if(RegGetValueW(HKEY_CURRENT_USER,skin_key,L"GoldenTempleMain",RRF_RT_REG_DWORD,NULL,&temple_main,&temple_bytes)==ERROR_SUCCESS && temple_main==1)
        select_temple_view(TRUE,current_temple_skin);
    MSG m;
    while(GetMessageW(&m,NULL,0,0)>0){
        if(m.message==WM_KEYDOWN && m.wParam==VK_F10 && (m.hwnd==win || IsChild(win,m.hwnd))){
            SendMessageW(win,WM_COMMAND,MENU_FIRST,0);
            continue;
        }
        // A custom-drawn view owns its keyboard; do not tab into controls
        // covered by it or let IsDialogMessage consume transport shortcuts.
        if(temple_input_target(m.hwnd)){
            TranslateMessage(&m);DispatchMessageW(&m);continue;
        }
        if(!(story_window && IsDialogMessageW(story_window,&m)) &&
           !(world_window && IsDialogMessageW(world_window,&m)) &&
           !(chant_window && IsDialogMessageW(chant_window,&m)) &&
           !(book_window && IsDialogMessageW(book_window,&m)) &&
           !(scene_music_window && IsDialogMessageW(scene_music_window,&m)) &&
           !(scene_window && IsDialogMessageW(scene_window,&m)) && !forge_key(&m) && !metadata_key(&m) && !rabbit_dialog_key(&m) && !(roulette_window && IsDialogMessageW(roulette_window,&m)) &&
           !(floats[0] && IsDialogMessageW(floats[0],&m)) &&
           !(floats[1] && IsDialogMessageW(floats[1],&m)) && !IsDialogMessageW(h,&m)){
            TranslateMessage(&m);DispatchMessageW(&m);
        }
    }
    CoUninitialize();return 0;
}
