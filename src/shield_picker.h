/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <commdlg.h>
#include <shlobj.h>
#include "share_stream.h"
#include "shield_web.h"

typedef struct {WCHAR *path;DWORD cap;const WCHAR *title;BOOL share,save;} ShieldPick;

static INT_PTR CALLBACK shield_path_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    ShieldPick *p=(ShieldPick*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        p=(ShieldPick*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);
        if(p->title)SetWindowTextW(h,p->title);
        SetDlgItemTextW(h,2882,p->share?L"Enter a full local, mapped or UNC music path":L"Enter a full local or USB path");
        SendDlgItemMessageW(h,2881,EM_SETLIMITTEXT,p->cap-1,0);
        SetDlgItemTextW(h,2881,p->path);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK && p){
        GetDlgItemTextW(h,2881,p->path,p->cap);
        enum ShieldSource src=shield_source(p->path);
        BOOL remote=src==SHIELD_NETWORK_DRIVE || src==SHIELD_UNC;
        if(!((remote && p->share) || shield_plain_local(p->path))){
            SetDlgItemTextW(h,2882,L"Choose an absolute path on an allowed drive.");return TRUE;}
        if(p->save && GetFileAttributesW(p->path)!=INVALID_FILE_ATTRIBUTES &&
           MessageBoxW(h,L"Replace this file?",L"MANTRA",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return TRUE;
        EndDialog(h,IDOK);return TRUE;
    }
    return FALSE;
}
#ifdef __cplusplus
extern "C"
#endif
BOOL shield_local_open(OPENFILENAMEW *ofn);
static BOOL shield_file_picker_mode(OPENFILENAMEW *ofn,BOOL save,BOOL music,BOOL browse){
    GUID adapter;HANDLE lease=NULL;
    if(shield_request_mode(&adapter,&lease))return FALSE;
    if(lease){
        BOOL ok=save?GetSaveFileNameW(ofn):GetOpenFileNameW(ofn);
        CloseHandle(lease);return ok;
    }
    if(browse && !save && !music)return shield_local_open(ofn);
    ShieldPick data={ofn->lpstrFile,ofn->nMaxFile,ofn->lpstrTitle,music,save};
    return DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(2880),ofn->hwndOwner,shield_path_dialog,(LPARAM)&data)==IDOK;
}
static BOOL shield_file_picker(OPENFILENAMEW *ofn,BOOL save,BOOL music){
    return shield_file_picker_mode(ofn,save,music,FALSE);
}
static BOOL shield_folder_picker(BROWSEINFOW *browse,WCHAR out[MAX_PATH],BOOL music){
    GUID adapter;HANDLE lease=NULL;
    if(shield_request_mode(&adapter,&lease))return FALSE;
    if(lease){
        PIDLIST_ABSOLUTE item=SHBrowseForFolderW(browse);
        BOOL ok=item && SHGetPathFromIDListW(item,out);
        CoTaskMemFree(item);CloseHandle(lease);return ok;
    }
    out[0]=0;
    ShieldPick data={out,MAX_PATH,browse->lpszTitle,music,FALSE};
    return DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(2880),browse->hwndOwner,shield_path_dialog,(LPARAM)&data)==IDOK;
}
