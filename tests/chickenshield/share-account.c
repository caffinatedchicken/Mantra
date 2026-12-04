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
    /* The provisioner writes a single BOM-free UTF-16LE value and closes
       the pipe. Do not involve the runner's console encoding or C locale. */
    DWORD used=0,n=0;
    while(used<sizeof(password)-sizeof(WCHAR)){
        if(!ReadFile(GetStdHandle(STD_INPUT_HANDLE),(BYTE*)password+used,
                     sizeof(password)-sizeof(WCHAR)-used,&n,NULL)){
            if(GetLastError()==ERROR_BROKEN_PIPE)break;
            SecureZeroMemory(password,sizeof(password));return 2;
        }
        if(!n)break;
        used+=n;
    }
    if(!used || used%sizeof(WCHAR) || used>=sizeof(password)-sizeof(WCHAR)){
        SecureZeroMemory(password,sizeof(password));return 2;
    }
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
