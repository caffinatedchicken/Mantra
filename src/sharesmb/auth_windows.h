/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#include <winnetwk.h>
#include <wincred.h>
#include <strsafe.h>
#include <bcrypt.h>

typedef struct {
    WCHAR unc[32768], root[32768], server[256];
    WCHAR expected[CREDUI_MAX_USERNAME_LENGTH+1], user[CREDUI_MAX_USERNAME_LENGTH+1];
    WCHAR target[CRED_MAX_GENERIC_TARGET_NAME_LENGTH+1];
    WCHAR password[CREDUI_MAX_PASSWORD_LENGTH+1];
    BOOL save;
} ShareLogin;

/* Keep the application-owned plaintext on dedicated pages. Exclude them
   from normal Windows Error Reporting before requesting any credential. */
typedef HRESULT (WINAPI *ShareExclude)(const void *,DWORD);
typedef HRESULT (WINAPI *ShareUnexclude)(const void *);
static ShareLogin *share_login_alloc(void){
    HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    ShareExclude exclude=(ShareExclude)GetProcAddress(kernel,"WerRegisterExcludedMemoryBlock");
    ShareUnexclude undo=(ShareUnexclude)GetProcAddress(kernel,"WerUnregisterExcludedMemoryBlock");
    if(!exclude || !undo)return NULL;
    ShareLogin *s=VirtualAlloc(NULL,sizeof(*s),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!s)return NULL;
    if(FAILED(exclude(s,sizeof(*s)))){
        VirtualFree(s,0,MEM_RELEASE);return NULL;
    }
    return s;
}
static void share_login_free(ShareLogin *s){
    SecureZeroMemory(s,sizeof(*s));
    ShareUnexclude undo=(ShareUnexclude)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                     "WerUnregisterExcludedMemoryBlock");
    undo(s);
    VirtualFree(s,0,MEM_RELEASE);
}
static BOOL share_nt_hash(ShareLogin *s,BYTE out[16]){
    BCRYPT_ALG_HANDLE alg=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_MD4_ALGORITHM,NULL,0)<0)return FALSE;
    NTSTATUS rc=BCryptHash(alg,NULL,0,(BYTE*)s->password,
                          (ULONG)(wcslen(s->password)*sizeof(WCHAR)),out,16);
    BCryptCloseAlgorithmProvider(alg,0);
    if(!s->save)SecureZeroMemory(s->password,sizeof(s->password));
    return rc>=0;
}

static DWORD share_resolve(ShareLogin *s, const WCHAR *input) {
    if (!input || !*input) return ERROR_BAD_PATHNAME;
    WCHAR drive[3]={0};
    if (!_wcsnicmp(input,L"\\\\?\\UNC\\",8)) {
        if (FAILED(StringCchPrintfW(s->unc,32768,L"\\\\%ls",input+8))) return ERROR_BUFFER_OVERFLOW;
    } else {
        if (!_wcsnicmp(input,L"\\\\?\\",4)) input+=4;
        if (input[0] && input[1]==L':' && input[2]==L'\\') {
            drive[0]=input[0];drive[1]=L':';
            DWORD cap=32768, rc=WNetGetConnectionW(drive,s->unc,&cap);
            if(rc)return rc;
            if(FAILED(StringCchCatW(s->unc,32768,input+2)))return ERROR_BUFFER_OVERFLOW;
        } else if(FAILED(StringCchCopyW(s->unc,32768,input)))return ERROR_BUFFER_OVERFLOW;
    }
    if(wcsncmp(s->unc,L"\\\\",2) || s->unc[2]==L'.' || s->unc[2]==L'?')return ERROR_BAD_NET_NAME;
    WCHAR *host=s->unc+2,*slash=wcschr(host,L'\\');
    if(!slash || slash==host || !slash[1] || slash[1]==L'\\')return ERROR_BAD_NET_NAME;
    if(FAILED(StringCchCopyNW(s->server,256,host,slash-host)))return ERROR_BUFFER_OVERFLOW;
    WCHAR *end=wcschr(slash+1,L'\\');
    if(FAILED(StringCchCopyNW(s->root,32768,s->unc,end?(size_t)(end-s->unc):wcslen(s->unc))))return ERROR_BUFFER_OVERFLOW;
    DWORD size=ARRAYSIZE(s->expected);
    DWORD rc=WNetGetUserW(*drive?drive:s->root,s->expected,&size);
    if(!*drive && (rc==ERROR_NOT_CONNECTED || rc==ERROR_BAD_NET_NAME ||
        rc==ERROR_NO_NET_OR_BAD_PATH || rc==ERROR_BAD_DEVICE))s->expected[0]=0;
    else if(rc)return rc;
    return FAILED(StringCchPrintfW(s->target,ARRAYSIZE(s->target),L"MANTRA/ChickenShield%ls",s->root))?ERROR_BUFFER_OVERFLOW:0;
}
static BOOL share_credential(ShareLogin *s,const WCHAR *target,DWORD type) {
    PCREDENTIALW c=NULL;
    if(!CredReadW(target,type,0,&c))return FALSE;
    DWORD n=c->CredentialBlobSize;
    BOOL ok=c->UserName && *c->UserName && (!*s->expected || !_wcsicmp(c->UserName,s->expected))
        && n && n%sizeof(WCHAR)==0 && n<sizeof(s->password) && c->CredentialBlob
        && SUCCEEDED(StringCchCopyW(s->user,ARRAYSIZE(s->user),c->UserName));
    if(ok){
        memcpy(s->password,c->CredentialBlob,n);
        s->password[n/sizeof(WCHAR)]=0;
        size_t length=wcslen(s->password);
        ok=length && (length*sizeof(WCHAR)==n || (length+1)*sizeof(WCHAR)==n);
    }
    if(c->CredentialBlob)SecureZeroMemory(c->CredentialBlob,n);
    CredFree(c);
    if(!ok)SecureZeroMemory(s->password,sizeof(s->password));
    return ok;
}
static DWORD share_get_login(ShareLogin *s, HWND owner, BOOL prompt, BOOL rejected) {
    /* Domain passwords belong to Windows authentication packages. Only
       reuse a readable secret explicitly saved for this exact SMB share. */
    if(!rejected && (share_credential(s,s->target,CRED_TYPE_GENERIC) ||
        (*s->expected && share_credential(s,s->root,CRED_TYPE_GENERIC))))return 0;
    if(!prompt)return ERROR_NO_SUCH_LOGON_SESSION;
    SecureZeroMemory(s->password,sizeof(s->password));
    StringCchCopyW(s->user,ARRAYSIZE(s->user),s->expected);
    CREDUI_INFOW ui={sizeof(ui),owner,s->root,L"MANTRA network share",NULL};
    DWORD flags=CREDUI_FLAGS_GENERIC_CREDENTIALS|CREDUI_FLAGS_DO_NOT_PERSIST|
                CREDUI_FLAGS_ALWAYS_SHOW_UI;
    if(*s->expected)flags|=CREDUI_FLAGS_KEEP_USERNAME;
    s->save=FALSE;
    DWORD rc=CredUIPromptForCredentialsW(&ui,s->target,NULL,rejected?ERROR_LOGON_FAILURE:0,
              s->user,ARRAYSIZE(s->user),s->password,ARRAYSIZE(s->password),&s->save,flags);
    if(!rc && *s->expected && _wcsicmp(s->expected,s->user))rc=ERROR_INVALID_ACCOUNT_NAME;
    if(!rc){
        int choice=MessageBoxW(owner,
            L"Remember this share login in Windows Credential Manager after it succeeds?",
            s->root,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);
        s->save=(choice==IDYES);
    }
    return rc;
}
static DWORD share_finish_login(ShareLogin *s,BOOL authenticated) {
    DWORD rc=0;
    if(authenticated && s->save){
        CREDENTIALW c={0};
        c.Type=CRED_TYPE_GENERIC;c.Persist=CRED_PERSIST_LOCAL_MACHINE;
        c.TargetName=s->target;c.UserName=s->user;c.CredentialBlob=(BYTE*)s->password;
        c.CredentialBlobSize=(DWORD)(wcslen(s->password)*sizeof(WCHAR));
        if(!CredWriteW(&c,0))rc=GetLastError();
    }
    SecureZeroMemory(s->password,sizeof(s->password));s->save=FALSE;
    return rc;
}

#include <ws2tcpip.h>
#include <iphlpapi.h>
static NET_IFINDEX selected_share_index(const GUID *guid) {
    MIB_IF_ROW2 row={0};
    if(ConvertInterfaceGuidToLuid(guid,&row.InterfaceLuid) || GetIfEntry2(&row) ||
       row.OperStatus!=IfOperStatusUp)return 0;
    return row.InterfaceIndex;
}
#include <windns.h>
static BOOL cached_share_ip(const WCHAR *name,WCHAR *out,DWORD capacity){
    WORD types[]={DNS_TYPE_A,DNS_TYPE_AAAA};
    for(int i=0;i<2;i++){
        PDNS_RECORDW records=NULL;
        if(DnsQuery_W(name,types[i],DNS_QUERY_NO_WIRE_QUERY,NULL,&records,NULL))continue;
        BOOL ok=FALSE;
        for(PDNS_RECORDW p=records;p && !ok;p=p->pNext){
            if(p->wType==types[i])ok=InetNtopW(i?AF_INET6:AF_INET,&p->Data,out,capacity)!=NULL;
        }
        DnsRecordListFree(records,DnsFreeRecordList);
        if(ok)return TRUE;
    }
    return FALSE;
}
