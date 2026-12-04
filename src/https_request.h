/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

extern "C" {
__declspec(dllimport) int ShieldHTTPRequest(const GUID*,const WCHAR*,const WCHAR*,unsigned short,
    const void*,uint32_t,uintptr_t*,uint32_t*,long long*,WCHAR*,int);
__declspec(dllimport) int ShieldHTTPRead(uintptr_t,void*,uint32_t,uint32_t*);
__declspec(dllimport) void ShieldHTTPClose(uintptr_t);
}

struct Request{
    Internet session,conn,req;
    bool tls_error=false;
    uintptr_t protected_handle=0;
    uint32_t status=0;
    long long length=-1;
    wchar_t retry_after[128]{};
    ~Request(){if(protected_handle)ShieldHTTPClose(protected_handle);}
    Request()=default;
    Request(const Request&)=delete;
    Request& operator=(const Request&)=delete;

    bool open(const wchar_t *host,INTERNET_PORT port,const wchar_t *path,std::string *body=nullptr){
        GUID guid{};DWORD count=sizeof(guid);
        LONG rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\ChickenShield",L"Adapter",
                              RRF_RT_REG_BINARY,nullptr,&guid,&count);
        if(rc!=ERROR_FILE_NOT_FOUND && rc!=ERROR_PATH_NOT_FOUND){
            if(rc || count!=sizeof(guid))return false;
            return ShieldHTTPRequest(&guid,host,path,port,body?body->data():nullptr,body?(uint32_t)body->size():0,
                                     &protected_handle,&status,&length,retry_after,128)!=0;
        }
        session.h=WinHttpOpen(L"MANTRA (https://github.com/caffinatedchicken/Mantra)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
        if(!session.h || !WinHttpSetTimeouts(session.h,5000,8000,8000,10000))return false;
        conn.h=WinHttpConnect(session.h,host,port,0);if(!conn.h)return false;
        req.h=WinHttpOpenRequest(conn.h,body?L"POST":L"GET",path,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE);
        DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if(!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects)))return false;
        if(!WinHttpSendRequest(req.h,body?L"Content-Type: application/x-www-form-urlencoded\r\n":nullptr,
            body?(DWORD)-1:0,body?body->data():nullptr,body?(DWORD)body->size():0,body?(DWORD)body->size():0,0) ||
            !WinHttpReceiveResponse(req.h,nullptr)){tls_error=GetLastError()==ERROR_WINHTTP_SECURE_FAILURE;return false;}
        DWORD size=sizeof(status);
        if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr))return false;
        wchar_t value[32];size=sizeof(value);
        if(WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CONTENT_LENGTH,nullptr,value,&size,nullptr)){
            wchar_t *end=nullptr;auto n=wcstoll(value,&end,10);if(end!=value && !*end && n>=0)length=n;
        }
        size=sizeof(retry_after);
        if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CUSTOM,L"Retry-After",retry_after,&size,nullptr))retry_after[0]=0;
        return true;
    }

    bool read(void *buffer,DWORD n,DWORD *got){
        if(!protected_handle)return WinHttpReadData(req.h,buffer,n,got)!=0;
        uint32_t count=0;bool ok=ShieldHTTPRead(protected_handle,buffer,n,&count)!=0;*got=count;return ok;
    }
};
