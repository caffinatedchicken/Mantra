/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
enum EggAction {
    EGG_INIT=1, EGG_STATE, EGG_CREATE, EGG_UNLOCK, EGG_LOCK, EGG_CHANGE,
    EGG_BACKUP, EGG_RESTORE, EGG_RESET, EGG_OPTIONS, EGG_ROW, EGG_PUT,
    EGG_IMPORT, EGG_DELETE, EGG_REVEAL, EGG_SERVER, EGG_LASTFM, EGG_SUCCESS, EGG_CHECK_SERVER, EGG_SHELF_LOGIN, EGG_CHECK_SHELF
};
enum EggService { EGG_NAV=1, EGG_AMP, EGG_LAST, EGG_SHARE, EGG_SHELF };
enum EggState { EGG_ERROR=-1, EGG_NONE=0, EGG_LOCKED=1, EGG_OPEN=2 };
typedef struct EggRequest {
    int service, policy, index, minutes, seconds;
    long long used;
    WCHAR id[1024], account[512], destination[2048], path[MAX_PATH];
    WCHAR pass[256], next[256], secret[2049];
} EggRequest;
#ifndef EGG_DLL
#ifdef __cplusplus
extern "C" {
#endif
__declspec(dllimport) int EggVault(int, EggRequest *);
#ifdef __cplusplus
}
#endif
#endif
