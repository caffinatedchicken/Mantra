/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <userenv.h>
#include <sddl.h>
#include <vector>
#include <string>
#include <fstream>

// The profile is unique to this encoding operation. The original source,
// destination and user's music folder never receive an AppContainer ACL.
struct EncoderSandbox {
    std::wstring &failure;
    explicit EncoderSandbox(std::wstring &message):failure(message){}
    bool failed(const wchar_t *operation,DWORD code){
        failure=std::wstring(operation)+L" (Windows code "+std::to_wstring(code)+L")";
        return false;
    }
    PSID sid=nullptr;
    std::wstring name;
    std::filesystem::path dir;
    ~EncoderSandbox(){
        if(sid){
            DeleteAppContainerProfile(name.c_str());
            FreeSid(sid);
        }
    }
    bool create(){
        GUID guid;WCHAR id[40];
        if(FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,40))return false;
        name=L"MANTRA.Forge."+std::wstring(id+1,36);
        HRESULT profile=CreateAppContainerProfile(name.c_str(),L"MANTRA Album Forge",L"Offline encoder",nullptr,0,&sid);
        if(FAILED(profile))return failed(L"Could not create the offline encoder profile",profile);
        LPWSTR text=nullptr,path=nullptr;
        if(!ConvertSidToStringSidW(sid,&text))return false;
        HRESULT hr=GetAppContainerFolderPath(text,&path);
        LocalFree(text);
        if(FAILED(hr))return failed(L"Could not locate offline encoder storage",hr);
        dir=path;CoTaskMemFree(path);
        if(protected_share(dir.c_str()))return failed(L"Offline encoder requires local storage",ERROR_BAD_PATHNAME);
        // FFmpeg must write into the profile’s application data directory.
        dir/=L"LocalState";
        if(protected_share(dir.c_str()))return failed(L"Offline encoder storage is unavailable",ERROR_BAD_PATHNAME);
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
    bool launch(std::wstring &cmd,PROCESS_INFORMATION &pi){
        SIZE_T bytes=0;
        InitializeProcThreadAttributeList(nullptr,2,0,&bytes);
        if(!bytes)return false;
        std::vector<BYTE> storage(bytes);
        auto attrs=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(attrs,2,0,&bytes))return false;
        SECURITY_CAPABILITIES caps{};caps.AppContainerSid=sid;
        DWORD no_children=PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.lpAttributeList=attrs;
        bool ok=UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,&caps,sizeof(caps),nullptr,nullptr) &&
                UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY,&no_children,sizeof(no_children),nullptr,nullptr) &&
                CreateProcessW((dir/L"ffmpeg.exe").c_str(),cmd.data(),nullptr,nullptr,FALSE,
                               DETACHED_PROCESS|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,nullptr,dir.c_str(),&si.StartupInfo,&pi);
        DWORD launchError=ok?ERROR_SUCCESS:GetLastError();
        DeleteProcThreadAttributeList(attrs);
        if(!ok)return failed(L"Could not start the isolated encoder",launchError);
        HANDLE token=nullptr;DWORD app=0,bytesUsed=0;
        alignas(void*) BYTE identity[sizeof(TOKEN_APPCONTAINER_INFORMATION)+SECURITY_MAX_SID_SIZE]{};
        TOKEN_GROUPS capabilities{};
        ok=OpenProcessToken(pi.hProcess,TOKEN_QUERY,&token) &&
           GetTokenInformation(token,TokenIsAppContainer,&app,sizeof(app),&bytesUsed) && app &&
           GetTokenInformation(token,TokenAppContainerSid,identity,sizeof(identity),&bytesUsed) &&
           EqualSid(reinterpret_cast<TOKEN_APPCONTAINER_INFORMATION*>(identity)->TokenAppContainer,sid) &&
           GetTokenInformation(token,TokenCapabilities,&capabilities,sizeof(capabilities),&bytesUsed) && !capabilities.GroupCount;
        DWORD tokenError=ok?ERROR_SUCCESS:GetLastError();
        if(token)CloseHandle(token);
        if(ok && ResumeThread(pi.hThread)!=(DWORD)-1)return true;
        failed(L"Could not verify or resume the isolated encoder",ok?GetLastError():tokenError);
        TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return false;
    }
};
