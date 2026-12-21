// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "nav_ref.h"
#include <algorithm>
#include <cwchar>

namespace bawk_fm {
struct Tags {
    std::wstring artist,title,album;
};
inline bool valid(const std::wstring &s){
    if(s.empty() || s.size()>=160 || s.find_first_not_of(L' ')==s.npos)return false;
    for(auto c:s)if(c<32 || (c>=127 && c<=159) || (c>=0x200b && c<=0x200f) ||
        (c>=0x2028 && c<=0x202e) || (c>=0x2066 && c<=0x2069) ||
        std::wcschr(L"\\/@<>|[]{}",c))return false;
    return true;
}
inline Tags tags(const std::wstring &artist,const std::wstring &title,const std::wstring &album){
    if(!valid(artist) || !valid(title))return {};
    return {artist,title,valid(album)?album:L""};
}

// UI thread only. Inspect completed album lists without triggering lookup(),
// credential retrieval, a network request or filename-based tag inference.
template<class Albums,class Lists>
inline const Tags *cached(const std::wstring &path,const Albums &albums,const Lists &lists){
    NavRef ref;
    if(!nav_ref(path,ref))return nullptr;
    auto album=albums.find({ref.key,ref.id});
    if(album==albums.end())return nullptr;
    auto found=lists.find({ref.key,album->second});
    if(found==lists.end())return nullptr;
    const auto &q=*found->second;
    if(!q.done || !q.ok || q.songs.size()!=q.presenter.size())return nullptr;
    auto it=std::find(q.songs.begin(),q.songs.end(),path);
    if(it==q.songs.end())return nullptr;
    const auto &t=q.presenter[it-q.songs.begin()];
    return t.artist.empty() || t.title.empty()?nullptr:&t;
}
}
