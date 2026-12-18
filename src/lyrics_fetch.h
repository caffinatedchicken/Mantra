// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "lyrics_text.h"
#include "https_request.h"

namespace living {
inline wstring escape(const wstring &value){
    // public_name bounds the input to 160 UTF-16 code units.
    char bytes[640];
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),int(value.size()),bytes,sizeof(bytes),nullptr,nullptr);
    constexpr wchar_t hex[]=L"0123456789ABCDEF";
    wstring out;
    for(int i=0;i<n;++i){
        unsigned char c=bytes[i];
        if((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='_')out+=c;
        else{out+=L'%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
inline Page decode(const forge_lookup::Json &doc,bool timed){
    auto s=forge_lookup::plain(doc,timed?"syncedLyrics":"plainLyrics",131072);
    wstring text(s.size(),0);
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),text.data(),int(text.size()));
    if(!n)return {};
    text.resize(n);
    return parse(text,timed);
}

struct Lookup {
    MetadataPolicy policy;
    std::atomic<bool> done{false};
    Page page;
    wstring status;
    const wchar_t *fetch(const Track &track){
        if(!track.valid() || (policy.route!=ROUTE_CLUCKIFY && policy.route!=ROUTE_ADAPTER))return L"Lookup disabled.";
        auto artist=escape(track.artist),title=escape(track.title),album=escape(track.album);
        if(artist.empty() || title.empty() || (!track.album.empty() && album.empty()))return L"Invalid tags.";
        wstring path=L"/api/get?artist_name="+artist+L"&track_name="+title;
        if(!album.empty())path+=L"&album_name="+album;
        if(track.seconds)path+=L"&duration="+std::to_wstring(track.seconds);
        Request r;
        if(!r.open(L"lrclib.net",443,path.c_str(),nullptr,&policy))return r.failure();
        if(r.status==404)return L"No matching lyrics on LRCLIB.";
        if(r.status!=200)return L"LRCLIB unavailable. Try again later.";
        constexpr size_t limit=256*1024;
        std::string body;
        auto start=GetTickCount64();
        for(;;){
            char chunk[8192];DWORD n=0;
            if(policy.cancelled || GetTickCount64()-start>18000 || !r.read(chunk,sizeof(chunk),&n))return L"Lookup interrupted.";
            if(!n)break;
            if(body.size()+n>limit)return L"LRCLIB response too large.";
            body.append(chunk,n);
        }
        forge_lookup::Json doc;
        if(!forge_lookup::bounded_json(body,doc))return L"Invalid LRCLIB response.";
        auto &instrumental=forge_lookup::field(doc,"instrumental");
        if(instrumental.is<bool>() && instrumental.get<bool>())return L"Instrumental";
        page=decode(doc,true);
        if(page.lines.empty())page=decode(doc,false);
        page.estimate(track.seconds);
        if(page.lines.empty())return L"No usable lyrics on LRCLIB.";
        if(page.duration)return L"Estimated";
        return page.timed?L"Synced":L"Plain text · Scroll to read";
    }
};
}
