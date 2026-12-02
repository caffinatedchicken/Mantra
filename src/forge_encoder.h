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
    std::vector<std::wstring> args={encoder.wstring(),L"-nostdin",L"-v",L"error",L"-xerror",L"-n",
        L"-protocol_whitelist",L"file",L"-f",t.mp3?L"mp3":L"flac",L"-i",input.wstring(),};
    if(!cover.empty())args.insert(args.end(),{L"-protocol_whitelist",L"file",L"-f",L"image2",L"-pattern_type",L"none",L"-i",cover.wstring()});
    args.insert(args.end(),{L"-map",L"0:a:0",L"-map_metadata",L"0"});
    if(!cover.empty())args.insert(args.end(),{L"-map",L"1:v:0",L"-c:v",L"copy",L"-disposition:v",L"attached_pic"});
    else args.insert(args.end(),{L"-map",L"0:v:0?",L"-c:v",L"copy",L"-disposition:v",L"attached_pic"});
    auto audio=forge::audio_args(settings);args.insert(args.end(),audio.begin(),audio.end());
    args.insert(args.end(),{L"-metadata",L"album="+compilation,
        L"-metadata",L"album_artist=Various Artists",L"-metadata",L"tracktotal="+std::to_wstring(total),L"-metadata",L"disc=1/1",
        L"-metadata",L"track="+std::to_wstring(index)+L"/"+std::to_wstring(total),});
    if(!t.artist.empty())args.insert(args.end(),{L"-metadata",L"artist="+t.artist});
    if(!t.title.empty())args.insert(args.end(),{L"-metadata",L"title="+t.title});
    if(t.mp3 && settings.format==forge::Format::FLAC)args.insert(args.end(),{L"-metadata",L"COMMENT=Transcoded from lossy MP3"});
    args.push_back(output.wstring());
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
