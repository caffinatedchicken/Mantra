// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book_timeline.h"

// Local adapter. File identity is opaque to the transport and never a path.
// Keep the original seconds DWORD for compatibility with earlier previews.
#define BOOK_ROOT L"Software\\MANTRA\\Audiobooks"
static const WCHAR book_resume_key[]=BOOK_ROOT L"\\Resume";
static const WCHAR book_marks_key[]=BOOK_ROOT L"\\Bookmarks";
typedef struct {DWORD ms;WCHAR name[BOOK_NAME];} BookMark;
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
