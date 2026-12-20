// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <istream>
#include <cstring>

// Read only the movie clock and optional Nero chapter starts. Never allocate
// from box sizes, follow external references or walk arbitrary nested boxes.
namespace book_index {
struct Index {
    unsigned seconds=0,duration=0,count=0,chapter[255]{};
};
inline uint64_t number(const unsigned char *p,int n){
    uint64_t value=0;
    while(n--)value=(value<<8)|*p++;
    return value;
}
inline bool scan(std::istream &in,uint64_t pos,uint64_t end,int level,unsigned &budget,Index &result){
    auto read=[&](uint64_t at,unsigned char *p,int n){
        return !!in.seekg(at).read(reinterpret_cast<char*>(p),n);
    };
    while(pos<end){
        unsigned char b[32];
        if(!budget || end-pos<8 || !read(pos,b,8))return false;
        --budget;
        uint64_t size=number(b,4),header=8;
        if(!size)size=end-pos;
        else if(size==1){
            if(end-pos<16 || !read(pos+8,b+8,8))return false;
            header=16;size=number(b+8,8);
        }
        if(size<header || size>end-pos)return false;
        auto type=[&](const char *id){return !memcmp(b+4,id,4);};
        uint64_t data=pos+header,limit=pos+size;
        if((level==0 && type("moov")) || (level==1 && type("udta"))){
            if(!scan(in,data,limit,level+1,budget,result))return false;
        }else if(level==1 && type("mvhd")){
            if(limit-data<20 || !read(data,b,20) || b[0]>1)return false;
            bool extended=b[0]==1;
            if(extended && (limit-data<32 || !read(data,b,32)))return false;
            uint64_t scale=number(b+(extended?20:12),4),ticks=number(b+(extended?24:16),extended?8:4);
            if(!scale || !ticks || ticks>scale*7*86400 || ticks==(extended?UINT64_MAX:UINT32_MAX))return false;
            result.seconds=(unsigned)((ticks+scale-1)/scale);
            result.duration=(unsigned)((ticks*1000+scale-1)/scale);
        }else if(level==2 && type("chpl") && limit-data>=9 && read(data,b,9) && b[0]==1){
            unsigned count=b[8];data+=9;
            result.count=0;
            for(unsigned i=0;i<count;i++){
                if(limit-data<9 || !read(data,b,9) || b[8]>limit-data-9)break;
                uint64_t t=number(b,8)/10000;
                if(t>7000*86400 || (i && t<=result.chapter[i-1]))break;
                result.chapter[i]=(unsigned)t;
                data+=9+b[8];
                if(i+1==count)result.count=count;
            }
        }
        pos=limit;
    }
    return true;
}
inline Index parse(std::istream &in,uint64_t bytes){
    Index result;unsigned budget=8192;
    if(!scan(in,0,bytes,0,budget,result))return {};
    if(result.count && result.chapter[result.count-1]>=result.duration)result.count=0;
    return result;
}
}
