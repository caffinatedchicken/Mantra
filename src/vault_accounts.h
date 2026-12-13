// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "sharesmb/egg_api.h"


// This registry contains only identifiers from mounted catalogues. Network
// workers take a snapshot instead of reading the UI's tree on another thread.
struct MusicAccount {
    int service;
    wstring id,user,url;
    bool fill(EggRequest &q)const{
        q.service=service;
        if(id.size()>=ARRAYSIZE(q.id) || user.size()>=ARRAYSIZE(q.account) || url.size()>=ARRAYSIZE(q.destination))return false;
        wcscpy(q.id,id.c_str());wcscpy(q.account,user.c_str());wcscpy(q.destination,url.c_str());return true;
    }
};
static std::mutex vault_accounts_lock;
static std::map<wstring,MusicAccount> vault_accounts;
static MusicAccount music_account(const wstring &key,bool amp,const wstring &name,wstring url){
    while(url.size()>8 && url.back()==L'/')url.pop_back();
    return {amp?EGG_AMP:EGG_NAV,L"server/"+key,name,url};
}
static const MusicAccount last_account{EGG_LAST,L"last.fm",L"Discovery",L"https://ws.audioscrobbler.com/2.0/"};
static bool service_account(const wstring &key,MusicAccount &result){
    std::lock_guard<std::mutex> guard(vault_accounts_lock);
    auto it=vault_accounts.find(key);if(it==vault_accounts.end())return false;
    result=it->second;return true;
}
struct VaultBuffer {
    EggRequest *q=nullptr;
    using WerRegister=HRESULT(WINAPI*)(const void*,DWORD);
    using WerUnregister=HRESULT(WINAPI*)(const void*);
    WerUnregister remove=nullptr;
    VaultBuffer(){
        auto kernel=GetModuleHandleW(L"kernel32.dll");
        auto exclude=(WerRegister)GetProcAddress(kernel,"WerRegisterExcludedMemoryBlock");
        remove=(WerUnregister)GetProcAddress(kernel,"WerUnregisterExcludedMemoryBlock");
        if(!exclude || !remove)return;
        auto block=(EggRequest*)VirtualAlloc(nullptr,sizeof(EggRequest),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!block)return;
        if(FAILED(exclude(block,sizeof(*block)))){VirtualFree(block,0,MEM_RELEASE);return;}
        q=block;
    }
    VaultBuffer(const VaultBuffer&)=delete;
    VaultBuffer& operator=(const VaultBuffer&)=delete;
    ~VaultBuffer(){
        if(q){SecureZeroMemory(q,sizeof(*q));remove(q);VirtualFree(q,0,MEM_RELEASE);}
    }
};
static int vault_login(const MusicAccount &account,wstring &secret){
    VaultBuffer buf;
    if(!buf.q || !account.fill(*buf.q))return -1;
    int result=EggVault(account.service==EGG_LAST?EGG_LASTFM:EGG_SERVER,buf.q);
    if(result==1)secret.assign(buf.q->secret);
    return result;
}
static bool vault_store(const MusicAccount &account,const wstring &secret){
    VaultBuffer buf;
    if(!buf.q || !account.fill(*buf.q) || secret.empty() || secret.size()>=ARRAYSIZE(buf.q->secret))return false;
    buf.q->policy=-1;
    memcpy(buf.q->secret,secret.data(),secret.size()*sizeof(wchar_t));
    return EggVault(EGG_PUT,buf.q)==1;
}
static void vault_used(const MusicAccount &account){
    EggRequest req={};
    if(account.fill(req))EggVault(EGG_SUCCESS,&req);
}
