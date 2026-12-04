/* SPDX-License-Identifier: GPL-3.0-or-later
   Disposable runner provisioner. Loaded only into the setup process. */
#define UNICODE
#include <windows.h>
#include <winnetwk.h>
#include <wincred.h>
#include <strsafe.h>

__declspec(dllexport) DWORD WINAPI ConfigureShare(const WCHAR *operation,WCHAR *unc,
                                                   WCHAR *account,WCHAR *password){
    WCHAR target[1024],user[512];
    if(FAILED(StringCchPrintfW(target,ARRAYSIZE(target),L"MANTRA/ChickenShield%ls",unc)))
        return ERROR_BUFFER_OVERFLOW;
    if(!wcscmp(operation,L"cleanup")){
        CredDeleteW(target,CRED_TYPE_GENERIC,0);
        WNetCancelConnection2W(L"Y:",0,TRUE);
        return 0;
    }
    if(!password || !*password)return ERROR_INVALID_PARAMETER;
    BOOL map=!wcscmp(operation,L"map");
    if(map){
        NETRESOURCEW resource={0};
        resource.dwType=RESOURCETYPE_DISK;
        resource.lpRemoteName=unc;
        resource.lpLocalName=L"Y:";
        DWORD rc=WNetAddConnection2W(&resource,password,account,0);
        if(rc)return rc;
    }
    DWORD count=ARRAYSIZE(user);
    DWORD rc=WNetGetUserW(L"Y:",user,&count);
    if(rc)return rc;
    if(_wcsicmp(account,user))return ERROR_INVALID_ACCOUNT_NAME;
    if(map)return 0;
    CREDENTIALW c={0};
    c.Type=CRED_TYPE_GENERIC;c.Persist=CRED_PERSIST_LOCAL_MACHINE;
    c.TargetName=target;c.UserName=user;c.CredentialBlob=(BYTE*)password;
    c.CredentialBlobSize=(DWORD)(wcslen(password)*sizeof(WCHAR));
    return CredWriteW(&c,0)?0:GetLastError();
}
