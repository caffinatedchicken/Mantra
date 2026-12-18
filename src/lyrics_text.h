// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "metadata_results.h"

namespace living {
using std::wstring;
struct Track {
    wstring artist,album,title;
    unsigned seconds=0;
    bool valid()const{
        return forge_lookup::public_name(artist) && forge_lookup::public_name(title) &&
               (album.empty() || forge_lookup::public_name(album));
    }
};
struct Line { unsigned at;wstring text; };
struct Page {
    std::vector<Line> lines;
    bool timed=false;
    unsigned duration=0; // Nonzero only for locally estimated lines.
    bool follows()const{return timed || duration;}
    // Anchor a plain-text line to the music, interpolating on either side
    // so rewinding still works. Never rewrite a provider timestamp.
    void align(size_t anchor,unsigned ms){
        if(!duration || anchor>=lines.size())return;
        ms=std::min(ms,duration-1);
        for(size_t i=0;i<lines.size();++i){
            if(!i)lines[i].at=0;
            else if(i<anchor)lines[i].at=unsigned(1ULL*ms*i/anchor);
            else{
                auto count=lines.size()-anchor;
                lines[i].at=ms+unsigned((1ULL*(duration-ms)*(i-anchor)+count-1)/count);
            }
        }
    }
    void estimate(unsigned seconds){
        if(timed || !seconds || seconds>4294967)return;
        lines.erase(std::remove_if(lines.begin(),lines.end(),[](const Line &l){return l.text.empty();}),lines.end());
        if(lines.size()<2)return;
        duration=seconds*1000;
        align(0,0);
    }
    int index(unsigned ms)const{
        if(!follows())return -1;
        return int(std::upper_bound(lines.begin(),lines.end(),ms,
            [](unsigned t,const Line &line){return t<line.at;})-lines.begin())-1;
    }
};
inline bool stamp(const wstring &raw,size_t &pos,unsigned &at){
    size_t i=pos;
    if(i>=raw.size() || raw[i++]!='[')return false;
    auto digit=[&](){return i<raw.size() && raw[i]>='0' && raw[i]<='9';};
    unsigned minutes=0,ms=0;
    if(!digit())return false;
    while(digit()){
        minutes=minutes*10+(raw[i++]-'0');
        if(minutes>60000)return false;
    }
    if(i>=raw.size() || raw[i++]!=':' || !digit() || raw[i]>'5')return false;
    unsigned seconds=10*(raw[i++]-'0');
    if(!digit())return false;
    seconds+=raw[i++]-'0';
    if(i<raw.size() && (raw[i]=='.' || raw[i]==':')){
        ++i;if(!digit())return false;
        for(unsigned scale=100;digit() && scale;scale/=10)ms+=scale*(raw[i++]-'0');
    }
    if(i>=raw.size() || raw[i++]!=']')return false;
    at=60000*minutes+1000*seconds+ms;pos=i;return true;
}
inline Page parse(const wstring &text,bool timed){
    Page page;page.timed=timed;
    if(text.size()>131072)return {};
    for(size_t start=0;start<text.size();){
        auto end=text.find(L'\n',start);
        auto raw=text.substr(start,end-start);
        start=end==text.npos?text.size():end+1;
        if(!raw.empty() && raw.back()==L'\r')raw.pop_back();
        if(raw.size()>1024)return {};
        std::vector<unsigned> times;
        size_t pos=0;unsigned at;
        if(timed){
            while(stamp(raw,pos,at)){
                if(times.size()>=16)return {};
                times.push_back(at);
            }
        }else times.push_back(0);
        auto first=raw.find_first_not_of(L" \t",pos);
        auto words=first==raw.npos?(timed?L"♪":L""):raw.substr(first);
        if(page.lines.size()+times.size()>4096)return {};
        for(auto t:times)page.lines.push_back({t,words});
    }
    if(timed)std::stable_sort(page.lines.begin(),page.lines.end(),[](auto &a,auto &b){return a.at<b.at;});
    return page;
}
}
