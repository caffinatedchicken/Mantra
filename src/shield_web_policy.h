/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "shield_web.h"

// Serialize web startup and enabling protection across MANTRA instances in
// this logon session. Keep the runtime marker even after its last window
// closes: controller destruction does not prove browser-process exit.
static const wchar_t web_marker[]=L"Local\\MANTRA-WebView2-in-use-v1";
static HANDLE runtime_marker;
static HANDLE web_policy_lock(void){
    HANDLE lock=CreateMutexW(NULL,FALSE,L"Local\\MANTRA-WebView2-policy-v1");
    if(lock){
        DWORD rc=WaitForSingleObject(lock,3000);
        if(rc==WAIT_OBJECT_0 || rc==WAIT_ABANDONED)return lock;
        CloseHandle(lock);
    }
    return NULL;
}
static void web_policy_unlock(HANDLE lock){ReleaseMutex(lock);CloseHandle(lock);}
BOOL shield_allow_web(HWND owner){
    HANDLE lock=web_policy_lock();
    BOOL allowed=FALSE;
    if(lock){
        GUID guid;
        LONG rc=share_adapter(&guid);
        if(rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND){
            if(!runtime_marker)runtime_marker=CreateEventW(NULL,TRUE,FALSE,web_marker);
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
    HANDLE marker=OpenEventW(SYNCHRONIZE,FALSE,web_marker);
    DWORD rc=marker?ERROR_BUSY:GetLastError();
    if(marker)CloseHandle(marker);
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
