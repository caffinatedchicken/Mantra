/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "roulette.h"
enum { R_GENRE=2001,R_DRAW,R_TITLE,R_PATH,R_PLAY,R_ADD };
static Roulette *catalog;
static HWND roulette_window;
static HANDLE scanner;
static int picked;
#include "cover_view.h"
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
    int genre=(int)SendDlgItemMessageW(d,R_GENRE,CB_GETCURSEL,0,0)-1;
    picked=roulette_draw(catalog,genre,picked,&seed);
    show_cover(d);
    wchar_t title[1600]=L"";
    if(picked>=0)utf8_label(roulette_title(catalog,picked),title,1600);
    SetDlgItemTextW(d,R_TITLE,picked>=0?title:L"No FLAC albums found. Add a music folder to MANTRA.");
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
static INT_PTR CALLBACK roulette_dialog(HWND d,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_INITDIALOG:{
        roulette_window=d;catalog=roulette_create();picked=-1;
        BOOL ok=catalog!=NULL;
        for(HTREEITEM p=TreeView_GetRoot(albums);ok && p;p=TreeView_GetNextSibling(albums,p))
            if(folder_path(p))ok=roulette_root(catalog,folder_path(p));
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
    case WM_DRAWITEM:if(wp==2007){paint_cover((DRAWITEMSTRUCT*)lp);return TRUE;}break;
    case WM_TIMER:
        if(wp==2){poll_cover(d);return TRUE;}
        if(scanner && WaitForSingleObject(scanner,0)==WAIT_OBJECT_0){
            DWORD result=0;GetExitCodeThread(scanner,&result);CloseHandle(scanner);scanner=NULL;KillTimer(d,1);
            if(result!=1){SetDlgItemTextW(d,R_TITLE,L"Could not finish the library scan.");return TRUE;}
            SendDlgItemMessageW(d,R_GENRE,CB_ADDSTRING,0,(LPARAM)L"All genres");
            for(int i=0;i<roulette_genres(catalog);i++){
                wchar_t name[512];utf8_label(roulette_genre(catalog,i),name,512);
                SendDlgItemMessageW(d,R_GENRE,CB_ADDSTRING,0,(LPARAM)name);
            }
            SendDlgItemMessageW(d,R_GENRE,CB_SETCURSEL,0,0);EnableWindow(GetDlgItem(d,R_GENRE),TRUE);
            EnableWindow(GetDlgItem(d,R_DRAW),TRUE);draw_album(d);
        }
        return TRUE;
    case WM_COMMAND:
        switch(LOWORD(wp)){
        case R_GENRE:if(HIWORD(wp)!=CBN_SELCHANGE)return TRUE;
        case R_DRAW:if(!scanner && catalog)draw_album(d);return TRUE;
        case R_PLAY:case R_ADD:{
            if(picked<0)return TRUE;
            HTREEITEM item=album_node(roulette_path(catalog,picked));
            if(!item){SetDlgItemTextW(d,R_TITLE,L"Folder unavailable. Close Roulette and reopen it to rescan.");return TRUE;}
            TreeView_SelectItem(albums,item);load_tracks();choose_track();show_album_info();
            int count=(int)SendMessageW(tracks,LB_GETCOUNT,0,0);
            if(count<=0){SetDlgItemTextW(d,R_TITLE,L"No FLAC tracks available in this folder.");return TRUE;}
            if(LOWORD(wp)==R_ADD){enqueue_rows(0,count);DestroyWindow(d);return TRUE;}
            shuffle_on=FALSE;SetWindowTextW(shuffle_button,L"Shuffle: off");
            if(repeat_mode==REPEAT_ONE){repeat_mode=REPEAT_OFF;SetWindowTextW(repeat_button,L"Repeat: off");}
            play(0);DestroyWindow(d);return TRUE;
        }
        case IDCANCEL:SendMessageW(d,WM_CLOSE,0,0);return TRUE;
        }break;
    case WM_CLOSE:
        DestroyWindow(d);
        return TRUE;
    case WM_DESTROY:
        reset_cover(d);KillTimer(d,1);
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
