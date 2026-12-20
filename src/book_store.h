// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book_timeline.h"
#include <wincrypt.h>
#include <dpapi.h>

// Local adapter. File identity is opaque to the transport and never a path.
// Keep the original seconds DWORD for compatibility with earlier previews.
#define BOOK_ROOT L"Software\\MANTRA\\Audiobooks"
static const WCHAR book_resume_key[]=BOOK_ROOT L"\\Resume";
static const WCHAR book_marks_key[]=BOOK_ROOT L"\\Bookmarks";
typedef struct {DWORD ms;WCHAR name[BOOK_NAME];} BookMark;
static BOOL book_identity(const BY_HANDLE_FILE_INFORMATION *info,WCHAR *identity){
    if(!(info->nFileIndexLow || info->nFileIndexHigh) ||
       (info->dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE)))return FALSE;
    return swprintf(identity,80,L"%08lx%08lx%08lx-%08lx%08lx-%08lx%08lx",info->dwVolumeSerialNumber,
        info->nFileIndexHigh,info->nFileIndexLow,info->ftLastWriteTime.dwHighDateTime,
        info->ftLastWriteTime.dwLowDateTime,info->nFileSizeHigh,info->nFileSizeLow)>0;
}
// Only remember the last successfully played file, separately from progress.
// Opening the panel must never copy the book, launch FFmpeg or start audio.
typedef struct {WCHAR path[MAX_PATH],identity[80];DWORD duration;} BookLast;
static BOOL book_remember(const WCHAR *path,const WCHAR *identity,DWORD duration){
    if(!*identity)return FALSE;
    BookLast last={0};
    wcscpy(last.path,path);wcscpy(last.identity,identity);last.duration=duration;
    DATA_BLOB plain={sizeof(last),(BYTE*)&last},sealed={0};
    BOOL ok=CryptProtectData(&plain,NULL,NULL,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&sealed);
    SecureZeroMemory(&last,sizeof(last));
    if(!ok)return FALSE;
    LSTATUS result=RegSetKeyValueW(HKEY_CURRENT_USER,BOOK_ROOT,L"LastBook",REG_BINARY,sealed.pbData,sealed.cbData);
    LocalFree(sealed.pbData);
    return result==ERROR_SUCCESS;
}
static BOOL book_recall(BookLast *last){
    BYTE data[4096];
    DWORD size=sizeof(data);
    if(RegGetValueW(HKEY_CURRENT_USER,BOOK_ROOT,L"LastBook",RRF_RT_REG_BINARY,NULL,data,&size)!=ERROR_SUCCESS || !size)return FALSE;
    DATA_BLOB sealed={size,data},plain={0};
    if(!CryptUnprotectData(&sealed,NULL,NULL,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&plain))return FALSE;
    BOOL valid=plain.cbData==sizeof(*last);
    if(valid)memcpy(last,plain.pbData,sizeof(*last));
    SecureZeroMemory(plain.pbData,plain.cbData);LocalFree(plain.pbData);
    if(!valid || last->path[MAX_PATH-1] || last->identity[79] || !last->duration || last->duration>604800000)return FALSE;
    const WCHAR *ext=wcsrchr(last->path,L'.');
    if(!ext || (_wcsicmp(ext,L".m4b") && _wcsicmp(ext,L".m4a")))return FALSE;
    GUID adapter;
    HANDLE lease=NULL;
    if(shield_request_mode(&adapter,&lease)!=ERROR_SUCCESS)return FALSE;
    BOOL match=FALSE;
    if(shield_plain_local(last->path)){
        HANDLE file=CreateFileW(last->path,FILE_READ_ATTRIBUTES,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT,NULL);
        if(file!=INVALID_HANDLE_VALUE){
            BY_HANDLE_FILE_INFORMATION info;
            WCHAR identity[80];
            match=GetFileInformationByHandle(file,&info) && book_identity(&info,identity) && !wcscmp(identity,last->identity);
            CloseHandle(file);
        }
    }
    if(lease)CloseHandle(lease);
    return match;
}
static DWORD book_load_position(const WCHAR *identity){
    DWORD at=0,n=sizeof(at);
    return RegGetValueW(HKEY_CURRENT_USER,book_resume_key,identity,RRF_RT_REG_DWORD,NULL,&at,&n)==ERROR_SUCCESS?at:0;
}
static BOOL book_save_position(const WCHAR *identity,unsigned ms,BOOL finished){
    if(!*identity)return FALSE;
    DWORD seconds=ms/1000;
    if(finished || !seconds){
        LSTATUS status=RegDeleteKeyValueW(HKEY_CURRENT_USER,book_resume_key,identity);
        return status==ERROR_SUCCESS || status==ERROR_FILE_NOT_FOUND || status==ERROR_PATH_NOT_FOUND;
    }
    return RegSetKeyValueW(HKEY_CURRENT_USER,book_resume_key,identity,REG_DWORD,&seconds,sizeof(seconds))==ERROR_SUCCESS;
}
static int book_load_marks(const WCHAR *identity,BookMark *marks,unsigned duration){
    if(!*identity)return -1;
    DWORD bytes=BOOK_MARKS*sizeof(*marks);
    LSTATUS status=RegGetValueW(HKEY_CURRENT_USER,book_marks_key,identity,RRF_RT_REG_BINARY,NULL,marks,&bytes);
    if(status==ERROR_FILE_NOT_FOUND || status==ERROR_PATH_NOT_FOUND)return 0;
    if(status!=ERROR_SUCCESS || bytes%sizeof(*marks))return -1;
    int count=(int)(bytes/sizeof(*marks));
    for(int i=0;i<count;i++)
        if(marks[i].ms>=duration || !marks[i].name[0] || marks[i].name[BOOK_NAME-1])return -1;
    return count;
}
static BOOL book_save_marks(const WCHAR *identity,const BookMark *marks,unsigned count){
    if(!*identity || count>BOOK_MARKS)return FALSE;
    if(!count)return RegDeleteKeyValueW(HKEY_CURRENT_USER,book_marks_key,identity)==ERROR_SUCCESS;
    return RegSetKeyValueW(HKEY_CURRENT_USER,book_marks_key,identity,REG_BINARY,marks,count*sizeof(*marks))==ERROR_SUCCESS;
}
static DWORD book_choice(const WCHAR *name,DWORD limit,DWORD fallback){
    DWORD v=0,n=sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER,BOOK_ROOT,name,RRF_RT_REG_DWORD,NULL,&v,&n)==ERROR_SUCCESS && v<limit?v:fallback;
}
static void book_save_choice(const WCHAR *name,DWORD value){
    RegSetKeyValueW(HKEY_CURRENT_USER,BOOK_ROOT,name,REG_DWORD,&value,sizeof(value));
}
#undef BOOK_ROOT
