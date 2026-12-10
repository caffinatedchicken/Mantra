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
LONG shield_request_mode(GUID *adapter,HANDLE *lease){
    *lease=NULL;
    HANDLE lock=web_policy_lock();
    if(!lock)return ERROR_BUSY;
    LONG rc=share_adapter(adapter);
    if(rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND){
        wchar_t name[256];
        if(policy_name(L"native-network-active-v1",name))
            *lease=CreateEventW(NULL,TRUE,FALSE,name);
        rc=*lease?ERROR_SUCCESS:ERROR_ACCESS_DENIED;
    }
    web_policy_unlock(lock);
    return rc;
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
    if(RegDeleteKeyValueW(HKEY_CURRENT_USER,runtime_tickets,ticket)==ERROR_SUCCESS)--local_web_tickets;
}
static void finish_web_runtime_shutdown(void){
    ULONGLONG until=GetTickCount64()+15000;
    while(local_web_tickets>0 && GetTickCount64()<until){
        MSG message;
        if(PeekMessageW(&message,NULL,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
        else MsgWaitForMultipleObjects(0,NULL,FALSE,40,QS_ALLINPUT);
    }
}
BOOL shield_allow_web(HWND owner){
    HANDLE lock=web_policy_lock();
    BOOL allowed=FALSE;
    if(lock){
        GUID guid;
        LONG rc=share_adapter(&guid);
        if(rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND){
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
static LONG select_shield_adapter(HWND owner,const GUID *adapter){
    HANDLE lock=web_policy_lock();
    if(!lock)return ERROR_BUSY;
    wchar_t name[256];
    if(!policy_name(L"web-runtime-used-v1",name)){web_policy_unlock(lock);return ERROR_ACCESS_DENIED;}
    HANDLE marker=OpenEventW(SYNCHRONIZE,FALSE,name);
    DWORD rc=marker?ERROR_BUSY:GetLastError();
    if(marker)CloseHandle(marker);
    if(rc==ERROR_FILE_NOT_FOUND){
        if(!policy_name(L"native-network-active-v1",name)){web_policy_unlock(lock);return ERROR_ACCESS_DENIED;}
        HANDLE active=OpenEventW(SYNCHRONIZE,FALSE,name);
        rc=active?ERROR_BUSY:GetLastError();
        if(active){
            CloseHandle(active);web_policy_unlock(lock);
            MessageBoxW(owner,L"A network request is still open. Stop streaming or let the request finish, then select the adapter again.",
                        L"ChickenShield",MB_OK|MB_ICONINFORMATION);
            return ERROR_BUSY;
        }
    }
    if(rc==ERROR_FILE_NOT_FOUND && pending_web_count()!=0){
        web_policy_unlock(lock);
        MessageBoxW(owner,L"Windows has not confirmed that MANTRA’s web runtime finished. Close MANTRA and retry. If it was forcibly closed, restart Windows before enabling protection.",
                    L"ChickenShield",MB_OK|MB_ICONINFORMATION);
        return ERROR_BUSY;
    }
    if(rc==ERROR_FILE_NOT_FOUND){
        rc=RegSetKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",REG_BINARY,adapter,sizeof(*adapter));
    }
    web_policy_unlock(lock);
    if(rc==ERROR_BUSY){
        close_visual_for_shield();close_lyrics_for_shield();
        MessageBoxW(owner,L"A MANTRA session has used a web window. Close all MANTRA instances, reopen the player, then select the adapter before opening Lyrics or Psychedelic Mode. The new selection has not been applied.",
                    L"ChickenShield",MB_OK|MB_ICONINFORMATION);
    }
    return rc;
}
