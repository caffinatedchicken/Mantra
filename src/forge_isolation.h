/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <userenv.h>
#include <sddl.h>
#include <vector>
#include <string>
#include <fstream>

// Each offline operation has a fresh profile. The original source,
// destination and user's music folder never receive an AppContainer ACL.
struct OfflineSandbox {
    std::wstring &failure;
    const bool visual,hearing;
    explicit OfflineSandbox(std::wstring &message,bool renderer=false,bool sensor=false):failure(message),visual(renderer),hearing(sensor){}
    OfflineSandbox(const OfflineSandbox &)=delete;
    OfflineSandbox &operator=(const OfflineSandbox &)=delete;
    bool failed(const wchar_t *operation,DWORD code){
        failure=std::wstring(operation)+L" (Windows code "+std::to_wstring(code)+L")";
        return false;
    }
    PSID sid=nullptr;
    std::wstring name;
    std::filesystem::path dir;
    ~OfflineSandbox(){
        if(sid){
            DeleteAppContainerProfile(name.c_str());
            FreeSid(sid);
        }
    }
    bool create(){
        GUID guid;WCHAR id[40];
        if(FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,40))return false;
        name=(visual?L"MANTRA.Visual.":hearing?L"MANTRA.Hearing.":L"MANTRA.Forge.")+std::wstring(id+1,36);
        HRESULT profile=CreateAppContainerProfile(name.c_str(),visual?L"MANTRA Visualizer":hearing?L"MANTRA Story Sensor":L"MANTRA Album Forge",L"Offline worker",nullptr,0,&sid);
        if(FAILED(profile))return failed(L"Could not create the offline encoder profile",profile);
        LPWSTR text=nullptr,path=nullptr;
        if(!ConvertSidToStringSidW(sid,&text))return false;
        HRESULT hr=GetAppContainerFolderPath(text,&path);
        LocalFree(text);
        if(FAILED(hr))return failed(L"Could not locate offline encoder storage",hr);
        dir=path;CoTaskMemFree(path);
        if((visual||hearing)?!shield_plain_local(dir.c_str()):protected_share(dir.c_str()))return failed(L"Offline worker requires local storage",ERROR_BAD_PATHNAME);
        // FFmpeg must write into the profile’s application data directory.
        dir/=L"LocalState";
        if((visual||hearing)?!shield_plain_local(dir.c_str()):protected_share(dir.c_str()))return failed(L"Offline worker storage is unavailable",ERROR_BAD_PATHNAME);
        std::error_code error;
        std::filesystem::create_directory(dir,error);
        return !error || failed(L"Could not prepare offline encoder storage",error.value());
    }
    static bool stage(const std::filesystem::path &from,const std::filesystem::path &to){
        std::ifstream in(from,std::ios::binary);
        std::ofstream out(to,std::ios::binary);
        if(!in || !out)return false;
        char data[65536];
        while(in){
            in.read(data,sizeof(data));
            out.write(data,in.gcount());if(!out)return false;
        }
        out.close();return in.eof() && bool(out);
    }
    bool launch(std::wstring &cmd,PROCESS_INFORMATION &pi,HANDLE job=nullptr,HANDLE *frames=nullptr,bool transcribe=false,bool brain=false){
        if(!sid || (visual && (!job || !frames)) || (!visual && frames) || (hearing && !job) || (!visual && !hearing && job) || ((transcribe||brain) && !hearing) || (brain && !transcribe))return false;
        const DWORD count=visual?3:2;
        // Windows derives the AppContainer profile from LOCALAPPDATA.
        // Supply only OS folder locations, never the player's full environment.
        std::wstring environment;
        if(visual||hearing){
            WCHAR path[32768];
            for(auto key:{L"APPDATA",L"LOCALAPPDATA",L"SystemRoot"}){
                DWORD n=GetEnvironmentVariableW(key,path,32768);
                if(!n || n>=32768 || !shield_plain_local(path))
                    return failed(L"Missing local Windows folder",ERROR_ENVVAR_NOT_FOUND);
                environment+=key;environment+=L"=";environment+=path;
                environment.push_back(0);
            }
            environment.push_back(0);
        }
        SIZE_T bytes=0;
        InitializeProcThreadAttributeList(nullptr,count,0,&bytes);
        if(!bytes)return false;
        std::vector<BYTE> storage(bytes);
        auto attrs=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(attrs,count,0,&bytes))return false;
        SECURITY_CAPABILITIES caps{};caps.AppContainerSid=sid;
        DWORD no_children=PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.lpAttributeList=attrs;
        const auto exe=dir/(visual?L"MANTRA-Visual.exe":brain?L"MANTRA-Brain.exe":transcribe?L"MANTRA-Hearing.exe":L"ffmpeg.exe");
        bool ok=(!visual || UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,frames,
                                                       2*sizeof(HANDLE),nullptr,nullptr)) &&
                UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,&caps,sizeof(caps),nullptr,nullptr) &&
                UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY,&no_children,sizeof(no_children),nullptr,nullptr) &&
                CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,visual,
                               DETACHED_PROCESS|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT|
                               ((visual||hearing)?CREATE_UNICODE_ENVIRONMENT:0)|(hearing?BELOW_NORMAL_PRIORITY_CLASS:0),(visual||hearing)?environment.data():nullptr,dir.c_str(),&si.StartupInfo,&pi);
        DWORD launchError=ok?ERROR_SUCCESS:GetLastError();
        DeleteProcThreadAttributeList(attrs);
        if(!ok)return failed(L"Could not start the isolated worker",launchError);
        HANDLE token=nullptr;DWORD app=0,bytesUsed=0;
        alignas(void*) BYTE identity[sizeof(TOKEN_APPCONTAINER_INFORMATION)+SECURITY_MAX_SID_SIZE]{};
        TOKEN_GROUPS capabilities{};
        ok=OpenProcessToken(pi.hProcess,TOKEN_QUERY,&token) &&
           GetTokenInformation(token,TokenIsAppContainer,&app,sizeof(app),&bytesUsed) && app &&
           GetTokenInformation(token,TokenAppContainerSid,identity,sizeof(identity),&bytesUsed) &&
           EqualSid(reinterpret_cast<TOKEN_APPCONTAINER_INFORMATION*>(identity)->TokenAppContainer,sid) &&
           GetTokenInformation(token,TokenCapabilities,&capabilities,sizeof(capabilities),&bytesUsed) && !capabilities.GroupCount;
        if(ok && (visual||hearing))ok=AssignProcessToJobObject(job,pi.hProcess)!=FALSE;
        DWORD tokenError=ok?ERROR_SUCCESS:GetLastError();
        if(token)CloseHandle(token);
        if(ok && ResumeThread(pi.hThread)!=(DWORD)-1)return true;
        failed(L"Could not verify or resume the isolated worker",ok?GetLastError():tokenError);
        TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return false;
    }
};
using EncoderSandbox=OfflineSandbox;
