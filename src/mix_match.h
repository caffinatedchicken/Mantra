// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <map>
#include <vector>
#include <string>
#include <cwctype>
#include <tuple>
struct MixTrack{
    std::wstring path,title,album,source;
    unsigned bits=0,rate=0,kbps=0,seconds=0;
    bool mp3=false;
    std::wstring artist;
};
inline std::wstring mix_key(const std::wstring &value){
    std::wstring key;bool space=false;
    for(auto c:value){
        if(std::iswspace(c)){space=!key.empty();continue;}
        if(space)key+=L' ';
        space=false;key+=(wchar_t)std::towlower(c==L'’'?L'\'':c);
    }
    return key;
}
inline bool mix_word(const std::wstring &s,const std::wstring &word){
    for(auto pos=s.find(word);pos!=s.npos;pos=s.find(word,pos+1)){
        auto end=pos+word.size();
        if((!pos || !std::iswalnum(s[pos-1])) && (end==s.size() || !std::iswalnum(s[end])))return true;
    }
    return false;
}
inline void mix_consider(std::map<std::wstring,MixTrack> &matches,const MixTrack &track){
    auto it=matches.find(mix_key(track.title));
    if(it==matches.end())return;
    auto album=mix_key(track.album),title=it->first;
    for(auto word:{L"live",L"demo",L"acoustic",L"remix",L"karaoke",L"tribute"})
        if(mix_word(album,word) && !mix_word(title,word))return;
    auto rank=[](const MixTrack &t){
        auto a=mix_key(t.album);
        bool alternate=mix_word(a,L"remastered") || mix_word(a,L"remaster") || mix_word(a,L"alternative");
        return std::make_tuple(!alternate,!t.mp3,t.bits,t.rate,t.kbps);
    };
    if(it->second.path.empty() || rank(track)>rank(it->second))it->second=track;
}
