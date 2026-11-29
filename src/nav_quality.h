// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
struct NavQuality{unsigned bits=0,rate=0;int medium=0;unsigned kbps=0;};
inline std::string flac_medium(const unsigned char *p,size_t len){
    auto number=[&](uint32_t &n){
        if(len<4)return false;
        n=p[0]|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
        p+=4;len-=4;return true;
    };
    uint32_t vendor,count;
    if(!number(vendor) || vendor>len)return {};
    p+=vendor;len-=vendor;if(!number(count))return {};
    for(uint32_t i=0;i<count;i++){
        uint32_t n;if(!number(n) || n>len)return {};
        if(n<520){
            std::string value((const char*)p,n);
            auto pos=value.find('=');auto key=value.substr(0,pos);
            for(auto &c:key)if(c>='a' && c<='z')c-=32;
            if(pos!=value.npos && (key=="MEDIA" || key=="MEDIATYPE" || key=="SOURCEMEDIA" || key=="SOURCE"))return value.substr(pos+1);
        }
        p+=n;len-=n;
    }
    return {};
}
template<class Read> bool probe_flac(Read read,NavQuality &q,std::string &medium){
    unsigned char h[42];if(!read(h,sizeof(h)) || memcmp(h,"fLaC",4) || (h[4]&127)!=0 || h[5] || h[6] || h[7]!=34)return false;
    q.rate=(unsigned(h[18])<<12)|(unsigned(h[19])<<4)|(h[20]>>4);
    q.bits=1+((h[20]&1)<<4)+(h[21]>>4);
    size_t left=256*1024-sizeof(h);bool last=h[4]&128;
    while(!last && left>=4){
        if(!read(h,4))break;
        left-=4;last=h[0]&128;
        size_t n=(unsigned(h[1])<<16)|(unsigned(h[2])<<8)|h[3];
        if(n>left)break;
        std::vector<unsigned char> block(n);
        if(n && !read(block.data(),n))break;
        if((h[0]&127)==4){medium=flac_medium(block.data(),n);break;}
        left-=n;
    }
    return q.bits && q.rate;
}
inline std::wstring trimmed_nav_url(std::wstring s){
    while(s.size()>8 && s.back()==L'/')s.pop_back();
    return s;
}
inline bool same_login(const std::wstring &url,const std::wstring &user,const std::wstring &other,const std::wstring &account){
    return !user.empty() && user==account && trimmed_nav_url(url)==trimmed_nav_url(other);
}
