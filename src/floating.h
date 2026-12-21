/* SPDX-License-Identifier: GPL-3.0-or-later */
enum { LIBRARY_PANEL, QUEUE_PANEL, PANEL_COUNT };
static HWND floats[PANEL_COUNT];
static RECT geometry[PANEL_COUNT];
static HMENU window_menu;
#include "magnets.h"
enum { FREE_PANEL=-1, MAIN_PANEL=PANEL_COUNT };
static int attached_to[PANEL_COUNT]={FREE_PANEL,FREE_PANEL};
static POINT relative_pos[PANEL_COUNT];
static HWND panel_window(int slot){return slot==MAIN_PANEL ? win : floats[slot];}
static void move_attached(int parent){
    HWND host=panel_window(parent);
    if(!host || IsIconic(host))return;
    RECT r;GetWindowRect(host,&r);
    for(int i=0;i<PANEL_COUNT;i++){
        if(attached_to[i]!=parent || !floats[i] || IsIconic(floats[i]) || IsZoomed(floats[i]))continue;
        int x=r.left+relative_pos[i].x,y=r.top+relative_pos[i].y;
        RECT old;GetWindowRect(floats[i],&old);
        if(old.left!=x || old.top!=y)
            SetWindowPos(floats[i],NULL,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
}
static void magnet_move(int group,RECT *proposed){
    int best=13,anchor=FREE_PANEL,dx=0,dy=0;
    RECT other={0};
    for(int i=MAIN_PANEL;i>=0;i--){
        HWND candidate=panel_window(i);
        if(i==group || !candidate || IsIconic(candidate) || !IsWindowVisible(candidate))continue;
        if(i!=MAIN_PANEL && attached_to[i]==group)continue;
        RECT r;GetWindowRect(candidate,&r);
        int x,y,dist=snap_edge(*proposed,r,12,&x,&y);
        if(dist<best){best=dist;anchor=i;dx=x;dy=y;other=r;}
    }
    attached_to[group]=anchor;
    if(anchor==FREE_PANEL)return;
    OffsetRect(proposed,dx,dy);
    relative_pos[group]=(POINT){proposed->left-other.left,proposed->top-other.top};
}
static int panel_group(Anchor c){
    int id=GetDlgCtrlID(c.h);
    if(c.h==playlist || id==CLEAR_LIST || (c.y==157 && c.x==700))return QUEUE_PANEL;
    if(c.h==nav_search_box || c.h==albums || c.h==tracks || c.h==album_info || id==ALBUM_ADD || id==REMOVE_ROOT || c.y==157)return LIBRARY_PANEL;
    return -1;
}
static void float_layout(int group){
    HWND host=floats[group];if(!host || IsIconic(host))return;
    RECT r;GetClientRect(host,&r);
    int mid=r.right/2;
    for(int i=0;i<anchors_count;i++){
        Anchor a=anchors[i];
        if(panel_group(a)!=group || GetParent(a.h)!=host)continue;
        int x=10,y=14,w=r.right-20,h=22;
        if(a.h==playlist){y=46;h=r.bottom-y-10;}
        else if(a.h==nav_search_box){y=42;w=mid-14;h=24;}
        else if(a.h==albums || a.h==tracks){
            x=a.h==albums?10:mid+4;w=a.h==albums?mid-14:r.right-mid-14;
            y=a.h==albums?70:42;h=r.bottom-y-74;
        }else if(a.h==album_info){y=r.bottom-65;}
        else if(a.y==157){if(a.x==355)x=mid+4;w=mid-14;}
        else{
            w=a.width;h=30;
            if(group==QUEUE_PANEL)x=r.right-w-10;
            else{x=GetDlgCtrlID(a.h)==REMOVE_ROOT?115:10;y=r.bottom-37;}
        }
        MoveWindow(a.h,x,y,w,h,TRUE);
    }
}
static void toggle_float(int group);
static LRESULT CALLBACK floating_proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    int g=(int)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(m==WM_NCCREATE){
        g=(int)(INT_PTR)((CREATESTRUCTW*)lp)->lpCreateParams;
        SetWindowLongPtrW(h,GWLP_USERDATA,g);
    }
    if(track_drag_msg && m==track_drag_msg)return SendMessageW(win,m,wp,lp);
    switch(m){
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){g==LIBRARY_PANEL?410:280,230};return 0;
    case WM_MOVING:magnet_move(g,(RECT*)lp);return TRUE;
    case WM_WINDOWPOSCHANGED:
        if(floats[g]==h)move_attached(g);
        break;
    case WM_SIZE:float_layout(g);return 0;
    case WM_CLOSE:toggle_float(g);return 0;
    case WM_DROPFILES:drop_flac_files(h,(HDROP)wp);return 0;
    case WM_DRAWITEM:case WM_MEASUREITEM:case WM_COMMAND:case WM_NOTIFY:case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:
    case WM_ERASEBKGND:return SendMessageW(win,m,wp,lp);
    }
    return DefWindowProcW(h,m,wp,lp);
}
static void sync_main_size(BOOL compact){
    if(IsZoomed(win) || IsIconic(win))return;
    RECT r;GetWindowRect(win,&r);
    RECT want={0,0,0,compact?423:660};
    AdjustWindowRect(&want,WS_OVERLAPPEDWINDOW,FALSE);
    SetWindowPos(win,NULL,0,0,r.right-r.left,want.bottom-want.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
}
static void toggle_float(int group){
    BOOL was_compact=floats[0] && floats[1];
    HWND old=floats[group],target=win;
    if(!old){
        RECT r=geometry[group];
        if(r.right<=r.left){
            GetWindowRect(win,&r);r.left+=45+group*115;r.top+=55+group*35;
            r.right=r.left+(group==LIBRARY_PANEL?640:420);r.bottom=r.top+365;
        }
        target=CreateWindowExW(WS_EX_TOOLWINDOW,L"MantraPanel",group==LIBRARY_PANEL?L"MANTRA · Albums / artists":L"MANTRA · Playlist",
            WS_OVERLAPPEDWINDOW,r.left,r.top,r.right-r.left,r.bottom-r.top,win,NULL,GetModuleHandleW(NULL),(void*)(INT_PTR)group);
        if(!target)return;
        quiet_frame(target);floats[group]=target;
    }else{
        WINDOWPLACEMENT p={sizeof(p)};if(GetWindowPlacement(old,&p))geometry[group]=p.rcNormalPosition;
        attached_to[group]=FREE_PANEL;
        for(int i=0;i<PANEL_COUNT;i++)if(attached_to[i]==group)attached_to[i]=FREE_PANEL;
        floats[group]=NULL;
    }
    for(int i=0;i<anchors_count;i++){
        Anchor a=anchors[i];if(panel_group(a)!=group)continue;
        SetParent(a.h,target);
        if(old)MoveWindow(a.h,a.x,a.y,a.width,a.height,TRUE);
    }
    if(old){DestroyWindow(old);SetActiveWindow(win);}
    else{DragAcceptFiles(target,TRUE);float_layout(group);ShowWindow(target,SW_SHOW);}
    CheckMenuItem(window_menu,group==LIBRARY_PANEL?FLOAT_LIBRARY:FLOAT_QUEUE,MF_BYCOMMAND|(old?MF_UNCHECKED:MF_CHECKED));
    BOOL compact=floats[0] && floats[1];if(compact!=was_compact)sync_main_size(compact);
    layout_panels();
}
static LRESULT CALLBACK panel_header(HWND label,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR group){
    if(msg==WM_LBUTTONDOWN){
        POINT at={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(label,&at);
        if(DragDetect(label,at)){
            BOOL detached=floats[group]!=NULL;
            if(!detached)toggle_float((int)group);
            if(floats[group]){
                GetCursorPos(&at);
                if(!detached)SetWindowPos(floats[group],NULL,at.x-65,at.y-14,0,0,SWP_NOSIZE|SWP_NOZORDER);
                SendMessageW(floats[group],WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(at.x,at.y));
            }
        }
        return 0;
    }
    return DefSubclassProc(label,msg,wp,lp);
}
#include "start_layout.h"
static void arrange_listening_windows(void){
    MONITORINFO monitor={sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&monitor))return;
    RECT minimum={0,0,860,423},main,panels[2];
    AdjustWindowRect(&minimum,WS_OVERLAPPEDWINDOW,FALSE);
    if(!starter_rects(monitor.rcWork,minimum.right-minimum.left,minimum.bottom-minimum.top,&main,panels)){
        status(L"Not enough screen space for three windows at their minimum size.");return;
    }
    for(int i=0;i<PANEL_COUNT;i++)attached_to[i]=FREE_PANEL;
    if(IsZoomed(win) || IsIconic(win))ShowWindow(win,SW_RESTORE);
    for(int i=0;i<PANEL_COUNT;i++){
        if(!floats[i]){geometry[i]=panels[i];toggle_float(i);}
        if(!floats[i])return;
        if(IsZoomed(floats[i]) || IsIconic(floats[i]))ShowWindow(floats[i],SW_RESTORE);
    }
    SetWindowPos(win,NULL,main.left,main.top,main.right-main.left,main.bottom-main.top,SWP_NOACTIVATE|SWP_NOZORDER);
    for(int i=0;i<PANEL_COUNT;i++){
        RECT r=panels[i];
        SetWindowPos(floats[i],NULL,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
        attached_to[i]=MAIN_PANEL;relative_pos[i]=(POINT){r.left-main.left,r.top-main.top};
    }
    SetActiveWindow(win);
}
static void init_window_menu(void){
    WNDCLASSW cls={0};cls.lpfnWndProc=floating_proc;cls.lpszClassName=L"MantraPanel";
    cls.hInstance=GetModuleHandleW(NULL);cls.hCursor=LoadCursorW(NULL,IDC_ARROW);
    cls.hIcon=LoadIconW(cls.hInstance,MAKEINTRESOURCEW(1));RegisterClassW(&cls);
    for(int i=0;i<anchors_count;i++)if(anchors[i].y==157){
        HWND label=anchors[i].h;
        SetWindowLongPtrW(label,GWL_STYLE,GetWindowLongPtrW(label,GWL_STYLE)|SS_NOTIFY);
        SetWindowSubclass(label,panel_header,1,(DWORD_PTR)panel_group(anchors[i]));
    }
    HMENU bar=player_menu=CreatePopupMenu();window_menu=CreatePopupMenu();
    HMENU files=CreatePopupMenu();AppendMenuW(files,MF_STRING,ID_OPEN_FLAC,L"Open FLAC…");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)files,L"&Files");
    AppendMenuW(window_menu,MF_STRING,ARRANGE_WINDOWS,L"Arrange player, albums and playlist");
    AppendMenuW(window_menu,MF_STRING,FLOAT_LIBRARY,L"Float albums / artists");
    AppendMenuW(window_menu,MF_STRING,FLOAT_QUEUE,L"Float playlist");
    AppendMenuW(window_menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(window_menu,MF_STRING,RABBIT,L"Rabbit Hole…");
    AppendMenuW(window_menu,MF_STRING,LYRICS,L"Lyrics…");
    AppendMenuW(window_menu,MF_STRING,SOUNDSCAPES,L"Soundscapes…");
    AppendMenuW(window_menu,MF_STRING,BAWK_FM,L"BAWK FM lab…");
    AppendMenuW(window_menu,MF_STRING,AUDIOBOOKS,L"Audiobooks…");
    AppendMenuW(window_menu,MF_STRING,VISUALIZER,L"Psychedelic Mode…");
    AppendMenuW(window_menu,MF_STRING,ROULETTE,L"Album Roulette…");
    HMENU lists=CreatePopupMenu();
    AppendMenuW(lists,MF_STRING,EXPORT_PLAYLIST,L"Export Playlist…");
    AppendMenuW(lists,MF_STRING,SAVE_NAMED,L"Save playlist as…");
    AppendMenuW(lists,MF_STRING,ADD_NAMED,L"Add saved playlist…");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)lists,L"&Playlist");
    HMENU audio=audio_menu=CreatePopupMenu();output_menu=CreatePopupMenu();tuning_menu=CreatePopupMenu();
    DWORD shared=0,mode_bytes=sizeof(shared);
    RegGetValueW(HKEY_CURRENT_USER,queue_key,L"SharedOutput",RRF_RT_REG_DWORD,NULL,&shared,&mode_bytes);
    job.shared=shared==1;read_eq(queue_key,L"Equalizer",&job.eq);
    mode_menu=CreatePopupMenu();
    AppendMenuW(mode_menu,MF_STRING,MODE_EXCLUSIVE,L"WASAPI Exclusive");
    AppendMenuW(mode_menu,MF_STRING,MODE_SHARED,L"WASAPI Shared");
    CheckMenuRadioItem(mode_menu,MODE_EXCLUSIVE,MODE_SHARED,job.shared?MODE_SHARED:MODE_EXCLUSIVE,MF_BYCOMMAND);
    AppendMenuW(audio,MF_POPUP,(UINT_PTR)mode_menu,L"Output mode");
    AppendMenuW(audio,MF_STRING,OPEN_EQ,L"Equalizer…");
    AppendMenuW(audio,MF_POPUP,(UINT_PTR)output_menu,L"Output device");
    AppendMenuW(tuning_menu,MF_STRING,TUNE440,L"440 Hz (original)");
    AppendMenuW(tuning_menu,MF_STRING,TUNE432,L"432 Hz");
    CheckMenuRadioItem(tuning_menu,TUNE440,TUNE432,job.tuning==432?TUNE432:TUNE440,MF_BYCOMMAND);
    AppendMenuW(audio,MF_POPUP,(UINT_PTR)tuning_menu,L"Tuning (A4)");
    DWORD show=0,bytes=sizeof(show);
    RegGetValueW(HKEY_CURRENT_USER,queue_key,L"ShowSignalPath",RRF_RT_REG_DWORD,NULL,&show,&bytes);show_path=show==1;
    AppendMenuW(audio,MF_STRING|(show_path?MF_CHECKED:0),SHOW_SIGNAL_PATH,L"Show Signal Path");
    AppendMenuW(audio,MF_STRING,ALWAYS96,L"Always play 192 kHz at 96 kHz");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)audio,L"&Audio");
    HMENU sources=CreatePopupMenu();AppendMenuW(sources,MF_STRING,NAVIDROME,L"Navidrome (HTTPS)…");
    AppendMenuW(sources,MF_STRING,AMPACHE,L"Ampache (HTTPS)…");
    AppendMenuW(sources,MF_STRING,CACHE_SETTINGS,L"Audio cache…");
    AppendMenuW(sources,MF_STRING,EGG_MENU,L"Egg Vault…");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)sources,L"&Sources");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)window_menu,L"&Windows");attach_skin_menu(bar);
    center_menu=CreatePopupMenu();AppendMenuW(bar,MF_POPUP,(UINT_PTR)center_menu,L"&Status");
    HMENU help=CreatePopupMenu();AppendMenuW(help,MF_STRING,ABOUT_MANTRA,L"About MANTRA…");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)help,L"Help");
    int x=14;
    for(int i=0;i<GetMenuItemCount(bar);i++){
        wchar_t label[48];GetMenuStringW(bar,i,label,48,MF_BYPOSITION);
        const wchar_t *name=label[0]==L'&'?label+1:label;
        int width=24+(int)wcslen(name)*8;
        control(L"BUTTON",name,BS_OWNERDRAW|WS_TABSTOP,MENU_FIRST+i,x,3,width,26);
        x+=width+2;
    }
}
