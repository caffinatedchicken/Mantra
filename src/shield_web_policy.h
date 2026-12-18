/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "shield_web.h"
#include <sddl.h>
#include <strsafe.h>

// Serialize web startup and enabling protection across MANTRA instances in
// this logon session. Keep the runtime marker even after its last window
// closes: controller destruction does not prove browser-process exit.
// The adapter preference is per user and spans logon sessions. Give our
// coordination objects the same scope without touching shared runtimes.
static BOOL policy_name(const wchar_t *suffix,wchar_t name[256]){
    HANDLE token;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return FALSE;
    union { TOKEN_USER alignment; BYTE bytes[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]; } info;
    DWORD size=sizeof(info);LPWSTR sid=NULL;
    BOOL ok=GetTokenInformation(token,TokenUser,&info,size,&size) &&
            ConvertSidToStringSidW(((TOKEN_USER*)&info)->User.Sid,&sid);
    CloseHandle(token);
    if(ok)ok=SUCCEEDED(StringCchPrintfW(name,256,L"Global\\MANTRA-%ls-%ls",sid,suffix));
    if(sid)LocalFree(sid);
    return ok;
}
static HANDLE runtime_marker;
static HANDLE web_policy_lock(void){
    wchar_t name[256];
    if(!policy_name(L"network-mode-v1",name))return NULL;
    HANDLE lock=CreateMutexW(NULL,FALSE,name);
    if(lock){
        DWORD rc=WaitForSingleObject(lock,3000);
        if(rc==WAIT_OBJECT_0 || rc==WAIT_ABANDONED)return lock;
        CloseHandle(lock);
    }
    return NULL;
}
static void web_policy_unlock(HANDLE lock){ReleaseMutex(lock);CloseHandle(lock);}
static HANDLE network_lease(const WCHAR *kind){
    WCHAR name[256];
    return policy_name(kind,name)?CreateEventW(NULL,TRUE,FALSE,name):NULL;
}
static ShieldRoute acquire_route(GUID *adapter,HANDLE *lease,BOOL https){
    *lease=NULL;
    HANDLE lock=web_policy_lock();
    if(!lock)return ROUTE_BLOCKED;
    ShieldRoute route=shield_route(adapter);
    if(route==ROUTE_SYSTEM || (https && route!=ROUTE_BLOCKED)){
        *lease=network_lease(route==ROUTE_SYSTEM?L"native-network-active-v1":L"protected-https-active-v1");
        if(!*lease)route=ROUTE_BLOCKED;
    }
    web_policy_unlock(lock);
    return route;
}
LONG shield_request_mode(GUID *adapter,HANDLE *lease){
    return acquire_route(adapter,lease,FALSE)==ROUTE_BLOCKED?ERROR_ACCESS_DENIED:ERROR_SUCCESS;
}
ShieldRoute shield_https_mode(GUID *adapter,HANDLE *lease){
    return acquire_route(adapter,lease,TRUE);
}
// SMB handles may outlive their opener. Keep a process marker for adapter-only
// I/O, including the asynchronous UDP probe, until this player exits.
LONG shield_begin_adapter_io(GUID *adapter){
    static HANDLE marker;
    HANDLE lock=web_policy_lock();
    if(!lock)return ERROR_BUSY;
    BOOL allowed=shield_route(adapter)==ROUTE_ADAPTER;
    if(allowed && !marker)marker=network_lease(L"adapter-io-used-v1");
    LONG result=allowed && marker?ERROR_SUCCESS:ERROR_ACCESS_DENIED;
    web_policy_unlock(lock);
    return result;
}
static const WCHAR runtime_tickets[]=L"Software\\MANTRA\\ChickenShield\\PendingWebRuntimes";
static LONG pending_web_count(void){
    HKEY key;DWORD count=0;
    LONG rc=RegOpenKeyExW(HKEY_CURRENT_USER,runtime_tickets,0,KEY_QUERY_VALUE,&key);
    if(rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND)return 0;
    if(rc!=ERROR_SUCCESS)return -1;
    rc=RegQueryInfoKeyW(key,NULL,NULL,NULL,NULL,NULL,NULL,&count,NULL,NULL,NULL,NULL);
    RegCloseKey(key);
    return rc==ERROR_SUCCESS?(LONG)count:-1;
}
static LONG local_web_tickets;
void shield_trace_web(const char *event,LONG result){
    WCHAR enabled[2];
    if(GetEnvironmentVariableW(L"MANTRA_TEST_WEB_EVENTS",enabled,2)==1 && enabled[0]==L'1'){
        fprintf(stderr,"Web lifecycle: %s (0x%08lx)\n",event,(unsigned long)result);
        fflush(stderr);
    }
}
BOOL shield_mark_runtime(WCHAR ticket[40]){
    GUID id;HKEY key;
    if(FAILED(CoCreateGuid(&id)) || !StringFromGUID2(&id,ticket,40))return FALSE;
    HKEY parent;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\MANTRA\\ChickenShield",0,NULL,REG_OPTION_NON_VOLATILE,KEY_CREATE_SUB_KEY,NULL,&parent,NULL))return FALSE;
    LONG created=RegCreateKeyExW(parent,L"PendingWebRuntimes",0,NULL,REG_OPTION_VOLATILE,KEY_SET_VALUE,NULL,&key,NULL);
    RegCloseKey(parent);
    if(created!=ERROR_SUCCESS)return FALSE;
    LONG rc=RegSetValueExW(key,ticket,0,REG_NONE,NULL,0);RegCloseKey(key);
    if(rc==ERROR_SUCCESS)++local_web_tickets;
    return rc==ERROR_SUCCESS;
}
void shield_runtime_exited(const WCHAR *ticket){
    LONG rc=RegDeleteKeyValueW(HKEY_CURRENT_USER,runtime_tickets,ticket);
    shield_trace_web("runtime exited",rc);
    if(rc==ERROR_SUCCESS)--local_web_tickets;
}
BOOL shield_allow_web(HWND owner){
    HANDLE lock=web_policy_lock();
    BOOL allowed=FALSE;
    if(lock){
        GUID guid;
        if(shield_route(&guid)==ROUTE_SYSTEM){
            wchar_t name[256];
            if(!runtime_marker && policy_name(L"web-runtime-used-v1",name))runtime_marker=CreateEventW(NULL,TRUE,FALSE,name);
            allowed=runtime_marker!=NULL;
        }
        web_policy_unlock(lock);
    }
    if(!allowed)MessageBoxW(owner,L"This window is unavailable while ChickenShield protection is enabled or its settings cannot be verified.",
                             L"ChickenShield",MB_OK|MB_ICONINFORMATION);
    return allowed;
}
static BOOL marker_absent(const WCHAR *kind){
    WCHAR name[256];
    if(!policy_name(kind,name))return FALSE;
    HANDLE marker=OpenEventW(SYNCHRONIZE,FALSE,name);
    if(!marker)return GetLastError()==ERROR_FILE_NOT_FOUND;
    CloseHandle(marker);return FALSE;
}
static LONG select_shield_route(HWND owner,ShieldRoute target,const GUID *adapter,BOOL unlock_proxy){
    HANDLE lock=web_policy_lock();
    if(!lock){
        MessageBoxW(owner,L"Network settings are busy. Try again.",L"ChickenShield",MB_OK|MB_ICONINFORMATION);
        return ERROR_BUSY;
    }
    GUID current;
    ShieldRoute old=shield_route(&current);
    const WCHAR *reason=NULL;
    BOOL web_busy=FALSE;
    LONG rc=ERROR_SUCCESS;
    if((old==ROUTE_CLUCKIFY)!=unlock_proxy)
        reason=L"Network settings changed. Reopen Status before changing Proxy Lock.";
    else if(target!=ROUTE_SYSTEM && !marker_absent(L"web-runtime-used-v1")){
        web_busy=TRUE;
        reason=L"A MANTRA session has used a web window. Close all MANTRA instances and select protection before opening Lyrics or Psychedelic Mode. The new selection has not been applied.";
    }else if(target!=ROUTE_SYSTEM && pending_web_count()!=0)
        reason=L"Windows has not confirmed that MANTRA’s web runtime finished. Close MANTRA and retry. If it was forcibly closed, restart Windows before enabling protection.";
    else if((target!=ROUTE_SYSTEM && !marker_absent(L"native-network-active-v1")) ||
            !marker_absent(L"protected-https-active-v1"))
        reason=L"A network request is still open. Stop streaming or let the request finish, then try again.";
    else if(target==ROUTE_CLUCKIFY && !marker_absent(L"adapter-io-used-v1"))
        reason=L"Close all MANTRA instances after using SMB or testing an adapter. Then reopen MANTRA and enable Proxy Lock.";
    else if(target==ROUTE_CLUCKIFY)
        rc=RegSetKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",REG_SZ,gateway_tag,sizeof(gateway_tag));
    else if(target==ROUTE_ADAPTER && adapter)
        rc=RegSetKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",REG_BINARY,adapter,sizeof(*adapter));
    else if(target==ROUTE_SYSTEM){
        rc=RegDeleteKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter");
        if(rc==ERROR_FILE_NOT_FOUND)rc=ERROR_SUCCESS;
    }else rc=ERROR_INVALID_PARAMETER;
    web_policy_unlock(lock);
    if(web_busy){close_visual_for_shield();close_lyrics_for_shield();}
    if(reason){
        MessageBoxW(owner,reason,L"ChickenShield",MB_OK|MB_ICONINFORMATION);
        return ERROR_BUSY;
    }
    return rc;
}
