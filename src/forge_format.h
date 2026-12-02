// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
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
}
