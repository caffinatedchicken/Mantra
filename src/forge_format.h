// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <filesystem>
#include "mix_match.h"
#include <string>
#include <vector>
namespace forge {
enum class Format { Original, MP3, FLAC };
struct Settings {
    Format format=Format::Original;
    unsigned kbps=320,rate=44100,bits=16;
};
inline std::vector<std::wstring> audio_args(const Settings &s){
    if(s.format==Format::Original)return {L"-c:a",L"copy"};
    if(s.format==Format::MP3)return {L"-c:a",L"libmp3lame",L"-b:a",std::to_wstring(s.kbps)+L"k",L"-ar",std::to_wstring(s.rate)};
    return {L"-c:a",L"flac",L"-sample_fmt",s.bits==16?L"s16":L"s32",L"-bits_per_raw_sample",std::to_wstring(s.bits),L"-ar",std::to_wstring(s.rate)};
}
inline std::wstring filename(unsigned index,unsigned count,std::wstring title,bool mp3){
    auto n=std::to_wstring(index);size_t width=std::max(size_t(2),std::to_wstring(count).size());
    title.resize(std::min(size_t(80),title.size()));
    for(auto &c:title)if(c<32 || std::wstring(L"<>:\"/\\|?*").find(c)!=std::wstring::npos)c=L'_';
    if(!title.empty() && title.back()>=0xd800 && title.back()<=0xdbff)title.pop_back();
    return std::wstring(width-n.size(),L'0')+n+L" - "+title+(mp3?L".mp3":L".flac");
}
inline std::vector<std::wstring> command(const std::filesystem::path &encoder,const std::filesystem::path &input,const std::filesystem::path &output,
                   const std::filesystem::path &cover,const Settings &settings,const std::wstring &compilation,
                   const MixTrack &t,unsigned index,size_t total){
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
    return args;
}
}
