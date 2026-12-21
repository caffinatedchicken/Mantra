/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
// Read-only handoff to a separately started local experiment. Never expose a
// path, URL, queue handle, audio, login or raw archive note. No command channel.
static HWND bawk_window;
extern int nav_bawk_tags(const WCHAR*,WCHAR*,WCHAR*,WCHAR*);
static unsigned bawk_epoch;
static struct {
    HANDLE worker;
    unsigned generation,index,next;
    WCHAR path[32768],artist[160],album[160],title[160];
    BOOL valid;
} bawk;

static BOOL bawk_tag(WCHAR *dest,const char *src){
    if(!*src || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,src,-1,dest,160))return FALSE;
    for(const WCHAR *p=dest;*p;p++)if(*p<32 || wcschr(L"\\/@<>|",*p))return FALSE;
    return TRUE;
}
static DWORD WINAPI bawk_lookup(void *unused){
    HANDLE lease=NULL;
    if(!shield_plain_local(bawk.path) || !native_file_access(bawk.path,&lease))return 0;
    AlbumTags t={0};
    drflac *f=drflac_open_file_with_metadata_w(bawk.path,album_tags,&t,NULL);
    if(lease)CloseHandle(lease);
    if(!f)return 0;
    drflac_close(f);
    if(!bawk_tag(bawk.artist,*t.track_artist?t.track_artist:t.artist) ||
       !bawk_tag(bawk.title,t.title))return 0;
    if(!bawk_tag(bawk.album,t.album))bawk.album[0]=0;
    return 1;
}
static void bawk_clear(const WCHAR *message){
    bawk.valid=FALSE;
    if(!bawk_window)return;
    WCHAR old[160];
    GetDlgItemTextW(bawk_window,6501,old,160);
    if(!wcscmp(old,message))return;
    SetDlgItemTextW(bawk_window,6505,L"");
    for(int id=6502;id<=6504;id++)SetDlgItemTextW(bawk_window,id,L"");
    SetDlgItemTextW(bawk_window,6506,L"");
    SetDlgItemTextW(bawk_window,6501,message);
}
static void bawk_tick(BOOL active,ULONGLONG left,unsigned rate){
    DWORD result=0;
    if(bawk.worker && WaitForSingleObject(bawk.worker,0)==WAIT_OBJECT_0){
        GetExitCodeThread(bawk.worker,&result);
        CloseHandle(bawk.worker);bawk.worker=NULL;
    }
    if(!bawk_window)return;
    if(!job.shared){bawk_clear(L"Exclusive audio · presenter disabled");return;}
    if(!active || dragging || InterlockedCompareExchange(&job.paused,0,0)){
        bawk_clear(L"Waiting for playback in Shared mode");return;
    }
    int next=neighbour((int)shown_track,(int)job.following_count,1,repeat_mode,1);
    if(next<0 || (unsigned)next==shown_track || !job.following ||
       (queue_playing && shown_track+1==job.following_count &&
        (int)SendMessageW(playlist,LB_GETCOUNT,0,0)>(int)job.following_count)){
        bawk_clear(L"No confirmed next track");return;
    }
    const WCHAR *path=job.following[next],*dot=wcsrchr(path,L'.');
    BOOL remote=!wcsncmp(path,L"nav://",6);
    if(remote && IsDlgButtonChecked(bawk_window,6507)!=BST_CHECKED){
        bawk_clear(L"Enable cached server tags below for this track");return;
    }
    if(wcslen(path)>=32768 || (!remote && (!dot || _wcsicmp(dot,L".flac") || path[1]!=L':'))){
        bawk_clear(L"Choose a tagged local FLAC or a server album");return;
    }
    if(!bawk.valid || bawk.generation!=job.generation || bawk.index!=shown_track ||
       bawk.next!=(unsigned)next || wcscmp(path,bawk.path)){
        bawk_clear(L"Reading the next track");
        if(bawk.worker)return;
        bawk.generation=job.generation;bawk.index=shown_track;bawk.next=(unsigned)next;
        wcscpy(bawk.path,path);bawk.valid=TRUE;
        if(remote){
            result=nav_bawk_tags(path,bawk.artist,bawk.title,bawk.album);
        }else{
            bawk.worker=CreateThread(NULL,0,bawk_lookup,NULL,0,NULL);
            if(!bawk.worker)SetDlgItemTextW(bawk_window,6501,L"Metadata worker unavailable");
            return;
        }
    }
    if(bawk.worker)return;
    WCHAR label[64];
    if(result==1){
        SetDlgItemTextW(bawk_window,6502,bawk.artist);
        SetDlgItemTextW(bawk_window,6503,bawk.title);
        SetDlgItemTextW(bawk_window,6504,bawk.album);
        SetDlgItemTextW(bawk_window,6501,L"Up next · WASAPI Shared");
        swprintf(label,64,L"%lu-%u",GetCurrentProcessId(),++bawk_epoch);
        SetDlgItemTextW(bawk_window,6505,label);
    }else if(!GetWindowTextLengthW(GetDlgItem(bawk_window,6505))){
        SetDlgItemTextW(bawk_window,6501,remote?L"No cached tags · open album, then pause and resume":
                                                 L"No usable local artist/title tags");return;
    }
    swprintf(label,64,L"%llu s",left/rate);
    SetDlgItemTextW(bawk_window,6506,label);
}
static INT_PTR CALLBACK bawk_panel(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){bawk_window=h;theme_dialog(h);return TRUE;}
    if(msg==WM_COMMAND && LOWORD(wp)==6507){
        bawk_clear(L"Checking next track");return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){
        DestroyWindow(h);return TRUE;
    }
    if(msg==WM_DESTROY){bawk_window=NULL;bawk.valid=FALSE;return TRUE;}
    return FALSE;
}
static void bawk_open(HWND owner){
    if(!bawk_window)CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6500),owner,bawk_panel,0);
    if(bawk_window){ShowWindow(bawk_window,SW_RESTORE);SetForegroundWindow(bawk_window);}
}
