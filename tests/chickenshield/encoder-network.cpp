// SPDX-License-Identifier: GPL-3.0-or-later
// A test-only encoder substitute that tries both IP families against the
// disposable tunnel peer. Exercise the same launcher as packaged Album Forge.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>
#include <filesystem>
#include <cstdio>
#include "../../src/share_stream.h"
#include "../../src/forge_isolation.h"

static bool check_endpoint(int family, bool isolated){
    SOCKADDR_INET endpoint{};
    endpoint.si_family=(ADDRESS_FAMILY)family;
    if(family==AF_INET){
        endpoint.Ipv4.sin_port=htons(8443);
        InetPtonW(family,L"192.0.2.78",&endpoint.Ipv4.sin_addr);
    }else{
        endpoint.Ipv6.sin6_port=htons(8443);
        InetPtonW(family,L"fd37:97c3::78",&endpoint.Ipv6.sin6_addr);
    }
    SOCKET sock=socket(family,SOCK_STREAM,IPPROTO_TCP);
    if(sock==INVALID_SOCKET)return isolated && WSAGetLastError()==WSAEACCES;
    int result=connect(sock,(sockaddr*)&endpoint,family==AF_INET?sizeof(sockaddr_in):sizeof(sockaddr_in6));
    int error=result==SOCKET_ERROR?WSAGetLastError():0;
    closesocket(sock);
    return isolated?error==WSAEACCES:result==0;
}
static bool check_network(bool isolated){
    WSADATA data;
    if(WSAStartup(MAKEWORD(2,2),&data))return false;
    bool ipv4=check_endpoint(AF_INET,isolated);
    bool ipv6=check_endpoint(AF_INET6,isolated);
    WSACleanup();
    return ipv4 && ipv6;
}
static bool exercise_worker(bool visual){
    if(!check_network(false))return false;
    wchar_t self[32768];
    DWORD size=GetModuleFileNameW(nullptr,self,32768);
    std::wstring failure;
    OfflineSandbox sandbox(failure,visual);
    if(!size || size>=32768 || !sandbox.create())return false;
    auto exe=sandbox.dir/(visual?L"MANTRA-Visual.exe":L"ffmpeg.exe");
    if(!sandbox.stage(self,exe))return false;
    std::wstring command=L"\""+exe.wstring()+L"\" --isolated";
    PROCESS_INFORMATION process{};
    HANDLE job=nullptr,handles[2]{};
    if(visual){
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        job=CreateJobObjectW(nullptr,nullptr);
        handles[0]=CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,4096,nullptr);
        handles[1]=CreateEventW(&sa,FALSE,FALSE,nullptr);
        if(!job || !handles[0] || !handles[1])return false;
    }
    if(!sandbox.launch(command,process,job,visual?handles:nullptr))return false;
    if(visual)for(auto h:handles)CloseHandle(h);
    CloseHandle(process.hThread);
    DWORD code=1;
    if(WaitForSingleObject(process.hProcess,15000)==WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess,&code);
    else{
        TerminateProcess(process.hProcess,1);
        WaitForSingleObject(process.hProcess,INFINITE);
    }
    CloseHandle(process.hProcess);
    if(job)CloseHandle(job);
    return code==0 && check_network(false);
}
int wmain(int argc,wchar_t **argv){
    if(argc==2 && !wcscmp(argv[1],L"--isolated"))return check_network(true)?0:1;
    if(argc!=1 || FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
    bool ok=exercise_worker(false) && exercise_worker(true);
    CoUninitialize();
    if(ok)puts("Both fixture listeners reachable before and after the isolated encoder and visualizer test workers received access denied on IPv4 and IPv6.");
    return ok?0:1;
}
