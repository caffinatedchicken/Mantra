// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
struct NavRef{
    std::wstring key;
    std::string id;
};
inline bool nav_key(const std::wstring &s){
    if(s.size()!=38 || s.front()!=L'{' || s.back()!=L'}')return false;
    for(size_t i=1;i<37;i++){
        if(i==9 || i==14 || i==19 || i==24){if(s[i]!='-')return false;}
        else if(!((s[i]>='0' && s[i]<='9') || (s[i]>='a' && s[i]<='f') || (s[i]>='A' && s[i]<='F')))return false;
    }
    return true;
}
inline int nav_digit(wchar_t c){return c>=L'0' && c<=L'9'?c-L'0':c>=L'a' && c<=L'f'?c-L'a'+10:-1;}
inline bool nav_ref(const std::wstring &s,NavRef &ref){
    if(s.compare(0,6,L"nav://") || s.size()<49 || s[44]!='/')return false;
    auto key=s.substr(6,38);auto end=s.find(L'\\',45);
    if(!nav_key(key) || end==s.npos || end==45 || end-45>4096 || (end-45)%2 || end+1>=s.size())return false;
    std::string id;
    for(size_t i=45;i<end;i+=2){int a=nav_digit(s[i]),b=nav_digit(s[i+1]);if(a<0 || b<0)return false;id+=char(16*a+b);}
    ref={key,id};return true;
}
