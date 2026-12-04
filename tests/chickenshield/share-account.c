/* Disposable Windows runner only. Provision a real mapping and a scoped
   Credential Manager entry. The player never receives this program's stdin. */
#define UNICODE
#include <windows.h>
#include <winnetwk.h>
#include <wincred.h>
#include <stdio.h>
#include <wchar.h>
int wmain(int argc,wchar_t **argv){
    if(argc!=4)return 2;
    wchar_t target[1024],user[512],password[128]={0};
    if(swprintf(target,1024,L"MANTRA/ChickenShield%ls",argv[2])<0)return 2;
    if(!wcscmp(argv[1],L"cleanup")){
        CredDeleteW(target,CRED_TYPE_GENERIC,0);
        WNetCancelConnection2W(argv[3],0,TRUE);
        return 0;
    }
    if(!fgetws(password,128,stdin))return 2;
    password[wcscspn(password,L"\r\n")]=0;
    NETRESOURCEW resource={0};resource.dwType=RESOURCETYPE_DISK;
    resource.lpRemoteName=argv[2];resource.lpLocalName=L"Y:";
    BOOL map=!wcscmp(argv[1],L"map");
    DWORD rc=map?WNetAddConnection2W(&resource,password,argv[3],0):0;
    if(!rc){
        DWORD count=512;rc=WNetGetUserW(L"Y:",user,&count);
        if(!rc && _wcsicmp(argv[3],user))rc=ERROR_INVALID_ACCOUNT_NAME;
    }
    if(!rc && !map){
        CREDENTIALW c={0};c.Type=CRED_TYPE_GENERIC;c.Persist=CRED_PERSIST_LOCAL_MACHINE;
        c.TargetName=target;c.UserName=user;c.CredentialBlob=(BYTE*)password;
        c.CredentialBlobSize=(DWORD)(wcslen(password)*sizeof(WCHAR));
        if(!CredWriteW(&c,0))rc=GetLastError();
    }
    SecureZeroMemory(password,sizeof(password));
    if(rc)fwprintf(stderr,L"Mapping/credential setup error %lu\n",rc);
    return rc?1:0;
}
