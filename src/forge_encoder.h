// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "forge_format.h"
#include "mix_match.h"
#include <windows.h>
#include <atomic>
#include <filesystem>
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
                   const MixTrack &t,unsigned index,size_t total,const std::atomic<bool> &cancel){
    auto args=command(encoder,input,output,cover,settings,compilation,t,index,total);
    std::wstring cmd;
    for(const auto &arg:args){if(!cmd.empty())cmd+=L' ';cmd+=quote(arg);}
    STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(encoder.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&pi))return false;
    CloseHandle(pi.hThread);
    while(WaitForSingleObject(pi.hProcess,150)==WAIT_TIMEOUT){
        if(cancel){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);break;}
    }
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);return code==0;
}
}
