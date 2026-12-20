// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book_timeline.h"
#include <string>
#include <vector>

// The bundled MOV demuxer resolves QuickTime chapter references and text
// samples inside the offline sandbox. Only bounded FFmetadata is read back.
namespace book_index {
struct Chapter {unsigned ms;std::string title;};
inline bool decimal(const std::string &s,unsigned &value){
    if(s.empty() || s.size()>10)return false;
    uint64_t n=0;
    for(char c:s){
        if(c<'0' || c>'9')return false;
        n=n*10+c-'0';
    }
    if(n>UINT32_MAX)return false;
    value=(unsigned)n;return true;
}
inline std::vector<Chapter> chapters(const std::string &data,unsigned duration){
    std::vector<Chapter> list;
    if(data.size()>1024*1024 || data.compare(0,12,";FFMETADATA1") || data.find('\0')!=std::string::npos)return {};
    bool active=false,started=false;
    unsigned num=0,den=0;
    for(size_t i=0;i<data.size();){
        std::string line;
        while(i<data.size()){
            char c=data[i++];
            if(c=='\n')break;
            if(c=='\\'){
                if(i==data.size())return {};
                c=data[i++];
                if(c=='\r' && i<data.size() && data[i]=='\n')++i;
            }
            if(c=='\r' && i<data.size() && data[i]=='\n')continue;
            if(line.size()<4096)line+=(unsigned char)c<' '?' ':c;
        }
        if(!line.empty() && line[0]=='['){
            if(active && !started)return {};
            active=line=="[CHAPTER]";started=false;num=den=0;
        }else if(active && !line.compare(0,9,"TIMEBASE=")){
            size_t slash=line.find('/',9);
            if(slash==std::string::npos || !decimal(line.substr(9,slash-9),num) ||
               !decimal(line.substr(slash+1),den) || !num || !den)return {};
        }else if(active && !line.compare(0,6,"START=")){
            unsigned t;
            if(started || !num || !decimal(line.substr(6),t) || list.size()>=BOOK_CHAPTERS)return {};
            uint64_t ticks=uint64_t(t)*num;
            if(ticks>uint64_t(den)*7*86400)return {};
            unsigned ms=(unsigned)(ticks*1000/den);
            if(ms>=duration || (!list.empty() && ms<=list.back().ms))return {};
            list.push_back({ms,{}});started=true;
        }else if(active && started && !line.compare(0,6,"title=")){
            list.back().title=line.substr(6,512);
        }
    }
    if(active && !started)return {};
    return list;
}
}
