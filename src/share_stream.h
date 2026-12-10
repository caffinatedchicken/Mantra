/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "shield_source.h"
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

static LONG share_adapter(GUID *adapter){
    DWORD size=sizeof(*adapter);
    LONG rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\ChickenShield",L"Adapter",
                         RRF_RT_REG_BINARY,NULL,adapter,&size);
    return !rc && size!=sizeof(*adapter)?ERROR_INVALID_DATA:rc;
}

static BOOL protected_share(const WCHAR *path){
    GUID adapter;
    enum ShieldSource source=shield_source(path);
    if(source!=SHIELD_NETWORK_DRIVE && source!=SHIELD_UNC)return FALSE;
    LONG rc=share_adapter(&adapter);
    return rc!=ERROR_FILE_NOT_FOUND && rc!=ERROR_PATH_NOT_FOUND;
}

static DWORD open_share(const WCHAR *path,HWND owner,int directory,int prompt,uintptr_t *out){
    GUID adapter;
    if(!protected_share(path))return ERROR_BAD_NET_NAME;
    DWORD error=share_adapter(&adapter);
    return error?error:ShieldOpen(path,&adapter,owner,directory,prompt,out);
}
