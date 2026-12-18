/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "shield_source.h"
#include "shield_web.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
__declspec(dllimport) DWORD ShieldOpen(const WCHAR*,const GUID*,HWND,int,int,uintptr_t*);
__declspec(dllimport) int ShieldNext(uintptr_t,WCHAR*,int,int*);
__declspec(dllimport) int ShieldAlive(uintptr_t);
__declspec(dllimport) int ShieldRead(uintptr_t,void*,int);
__declspec(dllimport) long long ShieldSeek(uintptr_t,long long,int);
__declspec(dllimport) void ShieldClose(uintptr_t);

#ifdef __cplusplus
}
#endif

// One atomic preference. Old players require a binary GUID and will fail
// closed on the string tag. A second flag could leave the two modes in conflict.
static const WCHAR shield_key[]=L"Software\\MANTRA\\ChickenShield";
static const WCHAR gateway_tag[]=L"CLUCKIFY-v1";
static ShieldRoute shield_route(GUID *adapter){
    union { GUID guid; WCHAR tag[sizeof(gateway_tag)/sizeof(WCHAR)]; } data;
    DWORD size=sizeof(data),type=0;
    LONG rc=RegGetValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",
                         RRF_RT_REG_BINARY|RRF_RT_REG_SZ|RRF_NOEXPAND,&type,&data,&size);
    if(rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND)return ROUTE_SYSTEM;
    if(rc!=ERROR_SUCCESS)return ROUTE_BLOCKED;
    if(type==REG_BINARY && size==sizeof(GUID)){
        *adapter=data.guid;return ROUTE_ADAPTER;
    }
    if(type==REG_SZ && size==sizeof(gateway_tag) && !memcmp(data.tag,gateway_tag,size))return ROUTE_CLUCKIFY;
    return ROUTE_BLOCKED;
}

// Check each existing component from the volume root down. Looking up the
// complete path first would let Windows follow a junction onto another share.
static BOOL shield_plain_local(const WCHAR *path){
    if(!path || !*path)return FALSE;
    if(!_wcsnicmp(path,L"\\\\?\\",4))path+=4;
    if(!((path[0]>=L'A' && path[0]<=L'Z') || (path[0]>=L'a' && path[0]<=L'z')) ||
       path[1]!=L':' || path[2]!=L'\\')return FALSE;
    WCHAR drive[]={path[0],L':',0},target[1024];
    if(!QueryDosDeviceW(drive,target,1024) ||
       (_wcsnicmp(target,L"\\Device\\HarddiskVolume",wcslen(L"\\Device\\HarddiskVolume")) && _wcsnicmp(target,L"\\Device\\CdRom",wcslen(L"\\Device\\CdRom"))))return FALSE;
    size_t n=wcslen(path);
    if(n>=32768 || wcschr(path+3,L'/') || wcschr(path+3,L':'))return FALSE;
    WCHAR *part=(WCHAR*)HeapAlloc(GetProcessHeap(),0,(n+1)*sizeof(WCHAR));
    if(!part)return FALSE;
    memcpy(part,path,(n+1)*sizeof(WCHAR));BOOL ok=TRUE;
    for(size_t start=3;start<n;){
        size_t end=start;while(end<n && part[end]!=L'\\')++end;
        if(end==start || part[end-1]==L'.' || part[end-1]==L' '){ok=FALSE;break;}
        WCHAR separator=part[end];part[end]=0;
        DWORD attr=GetFileAttributesW(part),err=GetLastError();part[end]=separator;
        if(attr==INVALID_FILE_ATTRIBUTES){
            if(err!=ERROR_FILE_NOT_FOUND && err!=ERROR_PATH_NOT_FOUND){ok=FALSE;break;}
        }else if(attr&FILE_ATTRIBUTE_REPARSE_POINT){ok=FALSE;break;}
        start=end+1;
    }
    HeapFree(GetProcessHeap(),0,part);return ok;
}

static BOOL protected_share(const WCHAR *path){
    GUID adapter;
    enum ShieldSource source=shield_source(path);
    if(!path || !*path || source==SHIELD_SERVER)return FALSE;
    if(shield_route(&adapter)==ROUTE_SYSTEM)return FALSE;
    return source==SHIELD_NETWORK_DRIVE || source==SHIELD_UNC || !shield_plain_local(path);
}

static DWORD open_share(const WCHAR *path,HWND owner,int directory,int prompt,uintptr_t *out){
    GUID adapter;
    enum ShieldSource source=shield_source(path);
    if(source!=SHIELD_NETWORK_DRIVE && source!=SHIELD_UNC)return ERROR_BAD_NET_NAME;
    DWORD error=shield_begin_adapter_io(&adapter);
    return error?error:ShieldOpen(path,&adapter,owner,directory,prompt,out);
}
