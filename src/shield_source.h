/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#include <wchar.h>

enum ShieldSource { SHIELD_UNKNOWN_FILE, SHIELD_SERVER, SHIELD_UNC, SHIELD_NETWORK_DRIVE };

/* Inspect only the path and the local DOS-device table. A disconnected share
   must not be opened merely because the user expanded the Status menu. */
static enum ShieldSource shield_source(const wchar_t *path) {
    if (!path || !*path) return SHIELD_UNKNOWN_FILE;
    if (!_wcsnicmp(path,L"nav://",6)) return SHIELD_SERVER;
    if (!_wcsnicmp(path,L"\\\\?\\UNC\\",8)) return SHIELD_UNC;
    if (!_wcsnicmp(path,L"\\\\?\\",4)) path+=4;
    else if (!_wcsnicmp(path,L"\\\\.\\",4)) return SHIELD_UNKNOWN_FILE;
    else if (path[0]==L'\\' && path[1]==L'\\') return SHIELD_UNC;
    if (!((path[0]>=L'A' && path[0]<=L'Z') || (path[0]>=L'a' && path[0]<=L'z')) || path[1]!=L':') return SHIELD_UNKNOWN_FILE;
    wchar_t drive[]={path[0],L':',0},target[8192];
    if (!QueryDosDeviceW(drive,target,8192)) return SHIELD_UNKNOWN_FILE;
    const wchar_t *prefixes[]={L"\\Device\\Mup\\",L"\\Device\\LanmanRedirector\\",L"\\Device\\WebDavRedirector\\",L"\\??\\UNC\\"};
    for (size_t i=0;i<sizeof(prefixes)/sizeof(prefixes[0]);i++)
        if (!_wcsnicmp(target,prefixes[i],wcslen(prefixes[i]))) return SHIELD_NETWORK_DRIVE;
    return SHIELD_UNKNOWN_FILE;
}
