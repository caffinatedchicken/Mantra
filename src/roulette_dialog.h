/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "roulette.h"
enum { R_GENRE=2001,R_DRAW,R_TITLE,R_PATH,R_PLAY,R_ADD };
static Roulette *catalog;
static HWND roulette_window;
static HANDLE scanner;
static int picked,remote_action;
static SIZE roulette_base;
static RECT roulette_rect[11];
int nav_roulette_catalog(Roulette*);
int nav_roulette_songs(const wchar_t*,const char*,int (*)(const wchar_t*));
#include "cover_view.h"
#include "discovery_ui.h"
static DWORD WINAPI scan_albums(void *context){
    Roulette *scan=context;
    int result=roulette_scan(scan,NULL);
    roulette_free(scan);
    return (DWORD)result;
}
static void utf8_label(const char *text,wchar_t *out,int capacity){
    out[0]=0;MultiByteToWideChar(CP_UTF8,0,text,-1,out,capacity);
}
static void draw_album(HWND d){
    DiscoveryFilter filter;int64_t now=time(NULL);
    BOOL valid=make_filter(&profile,&filter,now);
    int genre=(int)SendDlgItemMessageW(d,R_GENRE,CB_GETCURSEL,0,0);
    BOOL missing_genre=*profile.genre && genre<1;
    filter.genre=genre-1;
    BOOL needs_history=(filter.mode>=D_NEVER && filter.mode<=D_FORGOTTEN) ||
        filter.min_count || filter.max_count>=0 || filter.played_before || filter.played_after || profile.drawn || profile.played;
    BOOL history_ok=!needs_history || listening_enabled();
    picked=valid && history_ok && !missing_genre?roulette_discover(catalog,&filter,picked,now,&seed):-1;
    if(picked>=0 && listening_enabled() && listening_mark(catalog,picked,0)){
        ListeningStats h=roulette_get_stats(catalog,picked);h.last_draw=now;roulette_stats(catalog,picked,h);
    }
    int active=!!profile.library+!!profile.medium+!!profile.played+!!profile.drawn+!!*profile.genre;
    for(int i=0;i<12;i++)if(*profile.field[i])++active;
    wchar_t summary[180];swprintf(summary,180,L"%ls  ·  %d active filters",mode_names[profile.mode],active);
    SetDlgItemTextW(d,2010,summary);
    EnableWindow(GetDlgItem(d,2009),picked>=0 && listening_enabled());
    SetDlgItemTextW(d,2009,picked>=0 && roulette_get_stats(catalog,picked).favourite?L"Unfavourite":L"Favourite");
    show_cover(d);
    wchar_t title[1600]=L"";
    if(picked>=0)utf8_label(roulette_title(catalog,picked),title,1600);
    SetDlgItemTextW(d,R_TITLE,picked>=0?title:(!history_ok?L"Enable local listening history to use this filter or mode.":L"No albums match. Open Discovery to adjust your filters."));
    SetDlgItemTextW(d,R_PATH,picked>=0?roulette_path(catalog,picked):L"");
    EnableWindow(GetDlgItem(d,R_PLAY),picked>=0);EnableWindow(GetDlgItem(d,R_ADD),picked>=0);
}
static int contains_folder(const wchar_t *parent,const wchar_t *path){
    size_t n=wcslen(parent);
    return n && !_wcsnicmp(parent,path,n) && (!path[n] || path[n]==L'\\' || parent[n-1]==L'\\');
}
static HTREEITEM album_node(const wchar_t *path){
    HTREEITEM nodes=TreeView_GetRoot(albums);
    while(nodes){
        HTREEITEM match=NULL;
        for(HTREEITEM p=nodes;p;p=TreeView_GetNextSibling(albums,p)){
            const wchar_t *name=folder_path(p);
            if(!name)continue;
            if(!_wcsicmp(name,path))return p;
            if(contains_folder(name,path))match=p;
        }
        if(!match)return NULL;
        expand_folder(match);TreeView_Expand(albums,match,TVE_EXPAND);
        nodes=TreeView_GetChild(albums,match);
    }
    return NULL;
}
static void album_play_mode(void){
    shuffle_on=FALSE;SetWindowTextW(shuffle_button,L"Shuffle: off");
    if(repeat_mode==REPEAT_ONE){repeat_mode=REPEAT_OFF;SetWindowTextW(repeat_button,L"Repeat: off");}
}
static wchar_t **draw_tracks;
static unsigned draw_count,draw_capacity;
static int collect_draw_track(const wchar_t *path){
    if(draw_count==draw_capacity){
        unsigned size=draw_capacity?draw_capacity*2:16;
        void *rows=realloc(draw_tracks,size*sizeof(*draw_tracks));if(!rows)return 0;
        draw_tracks=rows;draw_capacity=size;
    }
    wchar_t *copy=_wcsdup(path);if(!copy)return 0;
    draw_tracks[draw_count++]=copy;return 1;
}
static void clear_draw_tracks(void){
    for(unsigned i=0;i<draw_count;i++)free(draw_tracks[i]);
    free(draw_tracks);draw_tracks=NULL;draw_count=draw_capacity=0;
}
static BOOL play_remote_draw(void){
    const wchar_t *device=selected_endpoint();
    if(!device || wcslen(device)>=1024 || !draw_count)return FALSE;
    int *rows=calloc(draw_count,sizeof(*rows));if(!rows)return FALSE;
    for(unsigned i=0;i<draw_count;i++)rows[i]=(int)i;
    halt();album_play_mode();album_selection=queue_selected=FALSE;
    order_rows=rows;job.following=draw_tracks;job.following_count=draw_count;
    draw_tracks=NULL;draw_count=draw_capacity=0;
    job.base_index=shown_track=job.seek_fraction=0;wcscpy(selected,job.following[0]);
    launch_selection((int)output_index,device,0);return TRUE;
}
static void resolve_remote(HWND d){
    int first=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
    int result=nav_roulette_songs(roulette_server(catalog,picked),roulette_album_id(catalog,picked),remote_action==R_PLAY?collect_draw_track:append_path);
    if(!result)return;
    KillTimer(d,3);
    if(result>0 && remote_action==R_PLAY && !play_remote_draw())result=-1;
    if(result<0){
        remote_action=0;clear_draw_tracks();
        while(SendMessageW(playlist,LB_GETCOUNT,0,0)>first)delete_queue_entry(first);
        SetDlgItemTextW(d,R_PATH,L"No playable tracks, or server unavailable. Draw again or check login.");
        for(int id=R_GENRE;id<=R_ADD;id++)EnableWindow(GetDlgItem(d,id),TRUE);
        return;
    }
    if(remote_action==R_ADD)save_playlist();
    DestroyWindow(d);
}
static INT_PTR CALLBACK roulette_dialog(HWND d,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_INITDIALOG:{theme_dialog(d);
        profile=(RouletteProfile){1};read_profile(queue_key,L"RouletteDiscovery",&profile);
        RECT bounds;GetClientRect(d,&bounds);roulette_base=(SIZE){bounds.right,bounds.bottom};
        int widgets[]={R_GENRE,R_DRAW,R_TITLE,R_PATH,R_PLAY,R_ADD,2007,2008,2009,2010,IDCANCEL};
        for(int i=0;i<11;i++){GetWindowRect(GetDlgItem(d,widgets[i]),&roulette_rect[i]);
            MapWindowPoints(NULL,d,(POINT*)&roulette_rect[i],2);}
        remote_action=0;roulette_window=d;catalog=roulette_create();picked=-1;
        BOOL ok=catalog && nav_roulette_catalog(catalog);
        for(HTREEITEM p=TreeView_GetRoot(albums);ok && p;p=TreeView_GetNextSibling(albums,p))
            if(folder_path(p) && !protected_share(folder_path(p)))ok=roulette_root(catalog,folder_path(p));
        for(int id=R_GENRE;id<=R_ADD;id++)if(id!=R_TITLE && id!=R_PATH)EnableWindow(GetDlgItem(d,id),FALSE);
        if(ok){
            roulette_retain(catalog);
            scanner=CreateThread(NULL,0,scan_albums,catalog,0,NULL);
            if(!scanner)roulette_free(catalog);
        }
        if(scanner){
            if(!SetTimer(d,1,100,NULL))SetDlgItemTextW(d,R_TITLE,L"Could not monitor scan. Close Roulette and try again.");
        }
        else SetDlgItemTextW(d,R_TITLE,L"Could not start the library scan.");
        return TRUE;
    }
    case WM_SIZE:
        if(d==roulette_window && roulette_base.cx){
            int dx=(int)LOWORD(lp)-roulette_base.cx,dy=(int)HIWORD(lp)-roulette_base.cy;
            int widgets[]={R_GENRE,R_DRAW,R_TITLE,R_PATH,R_PLAY,R_ADD,2007,2008,2009,2010,IDCANCEL};
            for(int i=0;i<11;i++){
                RECT r=roulette_rect[i];int id=widgets[i];
                if(id==R_DRAW || id==2009 || id==IDCANCEL)OffsetRect(&r,dx,0);
                if(id==R_GENRE || id==R_TITLE || id==R_PATH || id==2010)r.right+=dx;
                if(id==R_PLAY || id==R_ADD || id==2008 || id==2009 || id==2010 || id==IDCANCEL)OffsetRect(&r,0,dy);
                if(id==R_PATH)r.bottom+=dy;
                MoveWindow(GetDlgItem(d,id),r.left,r.top,r.right-r.left,id==R_GENRE?150:r.bottom-r.top,TRUE);
            }
        }
        return TRUE;
    case WM_GETMINMAXINFO:{
        RECT r={0,0,392,190};MapDialogRect(d,&r);
        AdjustWindowRectEx(&r,GetWindowLongW(d,GWL_STYLE),FALSE,GetWindowLongW(d,GWL_EXSTYLE));
        ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){r.right-r.left,r.bottom-r.top};return TRUE;
    }
    case WM_DRAWITEM:if(wp==2007){paint_cover((DRAWITEMSTRUCT*)lp);return TRUE;}break;
    case WM_TIMER:
        if(wp==3){resolve_remote(d);return TRUE;}
        if(wp==2){poll_cover(d);return TRUE;}
        if(scanner && WaitForSingleObject(scanner,0)==WAIT_OBJECT_0){
            DWORD result=0;GetExitCodeThread(scanner,&result);CloseHandle(scanner);scanner=NULL;KillTimer(d,1);
            if(result!=1){SetDlgItemTextW(d,R_TITLE,L"Could not finish the library scan.");return TRUE;}
            SendDlgItemMessageW(d,R_GENRE,CB_ADDSTRING,0,(LPARAM)L"All genres");
            for(int i=0;i<roulette_genres(catalog);i++){
                wchar_t name[512];utf8_label(roulette_genre(catalog,i),name,512);
                SendDlgItemMessageW(d,R_GENRE,CB_ADDSTRING,0,(LPARAM)name);
            }
            listening_load(catalog);
            int row=*profile.genre?(int)SendDlgItemMessageW(d,R_GENRE,CB_FINDSTRINGEXACT,-1,(LPARAM)profile.genre):0;
            SendDlgItemMessageW(d,R_GENRE,CB_SETCURSEL,row,0);EnableWindow(GetDlgItem(d,R_GENRE),TRUE);
            // The dialog template disables actions before WM_INITDIALOG.
            // Expose Draw only once Discovery can handle its first command.
            EnableWindow(GetDlgItem(d,2008),TRUE);
            EnableWindow(GetDlgItem(d,R_DRAW),TRUE);draw_album(d);
        }
        return TRUE;
    case WM_COMMAND:
        switch(LOWORD(wp)){
        case 2008:
            if(scanner || !catalog || remote_action)return TRUE;
            if(DialogBoxW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5100),d,discovery_dialog)==IDOK){
                RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"RouletteDiscovery",REG_BINARY,&profile,sizeof(profile));
                int row=*profile.genre?(int)SendDlgItemMessageW(d,R_GENRE,CB_FINDSTRINGEXACT,-1,(LPARAM)profile.genre):0;
                SendDlgItemMessageW(d,R_GENRE,CB_SETCURSEL,row,0);
            }
            listening_load(catalog);draw_album(d);return TRUE;
        case 2009:
            if(!scanner && picked>=0 && listening_mark(catalog,picked,1)){
                ListeningStats h=roulette_get_stats(catalog,picked);h.favourite=!h.favourite;roulette_stats(catalog,picked,h);
                SetDlgItemTextW(d,2009,h.favourite?L"Unfavourite":L"Favourite");
            }
            return TRUE;
        case R_GENRE:
            if(HIWORD(wp)!=CBN_SELCHANGE)return TRUE;
            if(selection(d,R_GENRE)>0)GetDlgItemTextW(d,R_GENRE,profile.genre,512);else profile.genre[0]=0;
            RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"RouletteDiscovery",REG_BINARY,&profile,sizeof(profile));
        case R_DRAW:if(!scanner && catalog)draw_album(d);return TRUE;
        case R_PLAY:case R_ADD:{
            if(picked<0)return TRUE;
            if(*roulette_server(catalog,picked)){
                remote_action=LOWORD(wp);SetDlgItemTextW(d,R_PATH,L"Loading server tracks…");
                for(int id=R_GENRE;id<=R_ADD;id++)EnableWindow(GetDlgItem(d,id),FALSE);
                SetTimer(d,3,100,NULL);resolve_remote(d);return TRUE;
            }
            HTREEITEM item=album_node(roulette_path(catalog,picked));
            if(!item){SetDlgItemTextW(d,R_TITLE,L"Folder unavailable. Close Roulette and reopen it to rescan.");return TRUE;}
            TreeView_SelectItem(albums,item);load_tracks();choose_track();show_album_info();
            int count=(int)SendMessageW(tracks,LB_GETCOUNT,0,0);
            if(count<=0){SetDlgItemTextW(d,R_TITLE,L"No FLAC tracks available in this folder.");return TRUE;}
            if(LOWORD(wp)==R_ADD){enqueue_rows(0,count);DestroyWindow(d);return TRUE;}
            album_play_mode();
            play(0);DestroyWindow(d);return TRUE;
        }
        case IDCANCEL:SendMessageW(d,WM_CLOSE,0,0);return TRUE;
        }break;
    case WM_CLOSE:
        DestroyWindow(d);
        return TRUE;
    case WM_DESTROY:
        clear_draw_tracks();reset_cover(d);KillTimer(d,1);
        roulette_cancel(catalog);
        if(scanner){CloseHandle(scanner);scanner=NULL;}
        roulette_free(catalog);catalog=NULL;
        roulette_window=NULL;
        return TRUE;
    }
    return FALSE;
}
static void open_roulette(void){
    if(roulette_window){if(IsIconic(roulette_window))ShowWindow(roulette_window,SW_RESTORE);SetForegroundWindow(roulette_window);return;}
    HWND d=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(2000),win,roulette_dialog,0);
    if(d)ShowWindow(d,SW_SHOW);
    else status(L"Could not open Album Roulette.");
}
