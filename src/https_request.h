/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <atomic>
#include <string>
#include "shield_web.h"
#include <winhttp.h>

struct Internet{
    HINTERNET h=nullptr;
    ~Internet(){if(h)WinHttpCloseHandle(h);}
};

extern "C" {
__declspec(dllimport) int ShieldHTTPRequest(const GUID*,const WCHAR*,const WCHAR*,unsigned short,
    const void*,uint32_t,uintptr_t*,uint32_t*,long long*,WCHAR*,int);
__declspec(dllimport) int ShieldShelfRequest(const GUID*,const WCHAR*,const WCHAR*,unsigned short,
    const void*,uint32_t,uintptr_t*,uint32_t*,long long*,const WCHAR*,const WCHAR*);
__declspec(dllimport) int ShieldCoverLocation(uintptr_t,WCHAR*,uint32_t);
__declspec(dllimport) int ShieldHTTPRead(uintptr_t,void*,uint32_t,uint32_t*);
__declspec(dllimport) void ShieldHTTPClose(uintptr_t);
}

// Keep a manual lookup bound to its initial mode across retries and artwork hops.
struct MetadataPolicy{
    GUID adapter{};
    ShieldRoute route=ROUTE_BLOCKED;
    std::atomic<bool> cancelled{false};
    bool capture(){
        HANDLE lease=nullptr;
        route=shield_https_mode(&adapter,&lease);
        if(lease)CloseHandle(lease);
        return route!=ROUTE_BLOCKED;
    }
    bool permits(const GUID &now,ShieldRoute current)const{
        return !cancelled && route==current && (route!=ROUTE_ADAPTER || IsEqualGUID(adapter,now));
    }
};

struct ShelfHTTP { const wchar_t *verb,*token; };
struct Request{
    struct ModeLease {
        HANDLE handle=nullptr;
        ~ModeLease(){if(handle)CloseHandle(handle);}
    } lease; // Destroyed after the WinHTTP handles.
    Internet session,conn,req;
    bool tls_error=false,proxy=false;
    const wchar_t *failure()const{
        if(tls_error)return L"TLS verification failed. Check the server certificate.";
        if(proxy)return L"Could not connect through CLUCKIFY (127.0.0.1:3687). Direct access is disabled.";
        return L"Connection failed. Check the HTTPS address, certificate and selected adapter.";
    }
    uintptr_t protected_handle=0;
    uint32_t status=0;
    long long length=-1;
    wchar_t retry_after[128]{};
    ~Request(){if(protected_handle)ShieldHTTPClose(protected_handle);}
    Request()=default;
    Request(const Request&)=delete;
    Request& operator=(const Request&)=delete;

    bool open(const wchar_t *host,INTERNET_PORT port,const wchar_t *path,std::string *body=nullptr,const MetadataPolicy *policy=nullptr,
              const ShelfHTTP *shelf=nullptr){
        if(shelf && (!policy || (body && body->size()>65536) || wcspbrk(shelf->token,L"\r\n")))return false;
        GUID guid{};
        ShieldRoute route=shield_https_mode(&guid,&lease.handle);
        if(route==ROUTE_BLOCKED || (policy && !policy->permits(guid,route)))return false;
        if(route==ROUTE_ADAPTER){
            if(shelf)return ShieldShelfRequest(&guid,host,path,port,body?body->data():nullptr,body?(uint32_t)body->size():0,
                &protected_handle,&status,&length,shelf->verb,shelf->token)!=0;
            return ShieldHTTPRequest(&guid,host,path,port,body?body->data():nullptr,body?(uint32_t)body->size():0,
                                     &protected_handle,&status,&length,retry_after,128)!=0;
        }
        const wchar_t *agent=policy || !wcscmp(host,L"musicbrainz.org")?
            L"MANTRA-Metadata/1.0 (https://github.com/caffinatedchicken/Mantra)":L"MANTRA (https://github.com/caffinatedchicken/Mantra)";
        // The proxy receives the original hostname in CONNECT. Never enter
        // adapter DNS, auto-proxy discovery or a direct retry in this mode.
        proxy=route==ROUTE_CLUCKIFY;
        session.h=proxy?WinHttpOpen(agent,WINHTTP_ACCESS_TYPE_NAMED_PROXY,L"127.0.0.1:3687",WINHTTP_NO_PROXY_BYPASS,0)
                       :WinHttpOpen(agent,WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
        if(!session.h || !(shelf?WinHttpSetTimeouts(session.h,3000,4000,4000,6000):WinHttpSetTimeouts(session.h,5000,8000,8000,10000)))return false;
        conn.h=WinHttpConnect(session.h,host,port,0);if(!conn.h)return false;
        req.h=WinHttpOpenRequest(conn.h,shelf?shelf->verb:body?L"POST":L"GET",path,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE);
        DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if(!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects)))return false;
        DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
        if((policy || proxy) && !WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))return false;
        if(shelf && !wcscmp(shelf->verb,L"GET") &&
           !WinHttpAddRequestHeaders(req.h,L"Cache-Control: no-cache",-1L,WINHTTP_ADDREQ_FLAG_ADD))return false;
        if(shelf && *shelf->token){
            std::wstring header=L"Authorization: Bearer ";
            header+=shelf->token;
            BOOL ok=WinHttpAddRequestHeaders(req.h,header.c_str(),(DWORD)header.size(),WINHTTP_ADDREQ_FLAG_ADD);
            SecureZeroMemory(header.data(),header.size()*sizeof(wchar_t));
            if(!ok)return false;
        }
        if(!WinHttpSendRequest(req.h,body?shelf?L"Content-Type: application/json\r\n":L"Content-Type: application/x-www-form-urlencoded\r\n":nullptr,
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

    std::wstring cover_location()const{
        WCHAR location[513]={};
        if(protected_handle){
            if(!ShieldCoverLocation(protected_handle,location,513))return {};
        }else{
            DWORD n=sizeof(location),index=0;
            if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_LOCATION,nullptr,location,&n,&index))return {};
            DWORD size=0;
            if(WinHttpQueryHeaders(req.h,WINHTTP_QUERY_LOCATION,nullptr,nullptr,&size,&index) ||
               GetLastError()!=ERROR_WINHTTP_HEADER_NOT_FOUND)return {};
        }
        return location;
    }
    bool read(void *buffer,DWORD n,DWORD *got){
        if(!protected_handle)return WinHttpReadData(req.h,buffer,n,got)!=0;
        uint32_t count=0;bool ok=ShieldHTTPRead(protected_handle,buffer,n,&count)!=0;*got=count;return ok;
    }
};
