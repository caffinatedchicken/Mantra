// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "forge_format.h"
#include "mix_match.h"
#include <windows.h>
#include <atomic>
#include <filesystem>
#include "share_stream.h"
#include "shield_web.h"
#include "forge_isolation.h"
namespace forge {
inline std::wstring quote(const std::wstring &arg){
    std::wstring out=L"\"";size_t slashes=0;
    for(wchar_t c:arg){
        if(c==L'\\'){++slashes;continue;}
        out.append(c==L'"'?2*slashes+1:slashes,L'\\');slashes=0;out+=c;
    }
    out.append(2*slashes,L'\\');return out+L'"';
}
inline bool encode(const std::filesystem::path &encoder,const std::filesystem::path &input,const std::filesystem::path &output,
                   const std::filesystem::path &cover,const Settings &settings,const std::wstring &compilation,
                   const MixTrack &t,unsigned index,size_t total,const std::atomic<bool> &cancel,std::wstring &failure){
    GUID adapter{};
    struct Lease{HANDLE handle=nullptr;~Lease(){if(handle)CloseHandle(handle);}} lease;
    if(shield_request_mode(&adapter,&lease.handle)!=ERROR_SUCCESS)return false;
    EncoderSandbox sandbox(failure);
    auto args=command(encoder,input,output,cover,settings,compilation,t,index,total);
    std::filesystem::path result;
    if(!lease.handle){
        if(protected_share(encoder.c_str()) || protected_share(input.c_str()) || protected_share(output.c_str()) ||
           (!cover.empty() && protected_share(cover.c_str())) || !sandbox.create())return false;
        auto exe=sandbox.dir/L"ffmpeg.exe",source=sandbox.dir/L"source.audio";
        std::filesystem::path artwork;
        if(!sandbox.stage(encoder,exe) || !sandbox.stage(input,source))return false;
        if(!cover.empty()){
            artwork=sandbox.dir/(L"cover"+cover.extension().wstring());
            if(!sandbox.stage(cover,artwork))return false;
        }
        result=sandbox.dir/(L"encoded"+output.extension().wstring());
        args=command(exe,source,result,artwork,settings,compilation,t,index,total);
    }
    std::wstring cmd;
    for(const auto &arg:args){if(!cmd.empty())cmd+=L' ';cmd+=quote(arg);}
    STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION pi{};
    if(!lease.handle){if(!sandbox.launch(cmd,pi))return false;}
    else if(!CreateProcessW(encoder.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&pi))return false;
    CloseHandle(pi.hThread);
    while(WaitForSingleObject(pi.hProcess,150)==WAIT_TIMEOUT){
        if(cancel){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);break;}
    }
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    if(cancel)return false;
    if(code){failure=L"Encoder exited with code "+std::to_wstring(code);return false;}
    return result.empty() || CopyFileW(result.c_str(),output.c_str(),TRUE);
}
}
