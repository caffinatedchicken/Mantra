// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "shelf_sync.h"
#include "book_chapters.h"

namespace shelf {
// Audiobookshelf's generated VOD playlist uses 6-second MPEG-TS segments.
// Only accept that layout. Never resolve a URL, key, map or file from a playlist.
constexpr unsigned segmentMs=6000;
inline unsigned segments(unsigned ms){return (ms+segmentMs-1)/segmentMs;}
inline string segmentName(unsigned i){return "output-"+std::to_string(i)+".ts";}
// One recovery budget per decoder input, even if its second segment is
// missing and the first must be fetched again from a replacement session.
struct SegmentRetry {
    static constexpr unsigned limit=45000;
    bool probed=false,reopened=false;
    unsigned backoff=0;
    enum Action { Wait, Probe, Reopen, Stop };
    Action missing(uint64_t elapsed){
        if(elapsed>=limit)return Stop;
        if(!reopened && elapsed>=25000)return Reopen;
        if(!reopened && !probed && elapsed>=2000){probed=true;return Probe;}
        return Wait;
    }
    unsigned delay(uint64_t elapsed){
        if(elapsed>=limit)return 0;
        backoff=std::min(backoff+300u,1500u);
        return std::min(backoff,limit-(unsigned)elapsed);
    }
};
inline bool playlist(const string &body,unsigned duration){
    if(body.empty() || body.size()>8*1024*1024 || body.find('\0')!=string::npos)return false;
    bool header=false,waiting=false,end=false;
    unsigned count=0;
    for(size_t at=0;at<body.size();){
        auto pos=body.find('\n',at);
        if(pos==string::npos)pos=body.size();
        if(pos-at>128)return false;
        string line=body.substr(at,pos-at);at=pos+1;
        if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.empty())continue;
        if(!header){if(line!="#EXTM3U")return false;header=true;continue;}
        if(end)return false;
        if(waiting){
            if(line!=segmentName(count))return false;
            count++;waiting=false;
        }else if(line=="#EXT-X-ENDLIST")end=true;
        else if(line.compare(0,8,"#EXTINF:")==0){
            if(count>=segments(duration) || line.back()!=',' || line.size()<10)return false;
            string seconds=line.substr(8,line.size()-9);
            if(seconds.find_first_not_of("0123456789.")!=string::npos)return false;
            char *tail=nullptr;
            double n=std::strtod(seconds.c_str(),&tail);
            if(*tail || !(n>0 && n<=6.001) ||
                std::abs(n*1000-std::min(segmentMs,duration-count*segmentMs))>2)return false;
            waiting=true;
        }else if(line!="#EXT-X-VERSION:3" && line!="#EXT-X-ALLOW-CACHE:NO" &&
                 line!="#EXT-X-TARGETDURATION:6" && line!="#EXT-X-MEDIA-SEQUENCE:0" &&
                 line!="#EXT-X-PLAYLIST-TYPE:VOD")return false;
    }
    return end && count==segments(duration);
}
inline bool streamBook(const Json &item,const string &id,Edition &ed,string &signature){
    if(!identifier(id) || str(item,"id")!=id || str(item,"mediaType")!="book")return false;
    const auto &media=field(item,"media");
    const auto &files=array(media,"audioFiles");
    if(files.empty() || files.size()>4096)return false;
    double seconds=num(media,"duration"),sum=0;
    signature.clear();
    for(auto &file:files){
        if(field(file,"exclude").is<bool>() && field(file,"exclude").get<bool>())continue;
        auto &meta=field(file,"metadata");
        auto ino=str(file,"ino");
        if(!identifier(ino))return false;
        auto t=num(file,"duration");
        if(t<=0 || t>604800)return false;
        sum+=t;
        signature+=ino+"/"+std::to_string(num(meta,"size"))+"/"+std::to_string(num(meta,"mtimeMs"))+"/"+std::to_string(t)+";";
    }
    if(seconds<=0)seconds=sum;
    if(sum<=0 || seconds<1 || seconds>604800 || std::abs(sum-seconds)>1.5)return false;
    ed={id,"","hls",str(field(media,"metadata"),"asin"),files.size(),1,(unsigned)std::llround(seconds*1000)};
    return ed.asin.size()<=100;
}
inline std::vector<book_index::Chapter> streamChapters(const Json &item,unsigned duration){
    std::vector<book_index::Chapter> out;
    for(auto &row:array(field(item,"media"),"chapters")){
        double seconds=num(row,"start");
        if(seconds<0 || seconds*1000>=duration || out.size()>=BOOK_CHAPTERS)break;
        unsigned at=(unsigned)std::llround(seconds*1000);
        if(at>=duration || (!out.empty() && out.back().ms>=at))continue;
        out.push_back({at,str(row,"title").substr(0,512)});
    }
    return out;
}
}
