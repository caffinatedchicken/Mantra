// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "now_fields.h"
#include "rabbit_quality.h"
#include "source_hint.h"
#include <string>
#include <sstream>

namespace folder_hints {
using std::wstring;

// Two different values for a field make it ambiguous for the whole folder.
struct Field {
    wstring value;
    bool conflict=false;
    void add(const wstring &s){
        if(!value.empty() && value!=s)conflict=true;
        value=conflict?L"":s;
    }
};
struct Hints {
    wstring artist,album;
    Field year,country,edition,medium,audio;
    wstring summary() const {
        wstring s;
        for(auto f:{&year,&country,&edition,&medium,&audio})if(!f->value.empty()){
            if(!s.empty())s+=L"   ·   ";
            s+=f->value;
        }
        return s;
    }
};

inline wstring trim(const wstring &s){
    auto first=s.find_first_not_of(L" ");
    return first==s.npos?L"":s.substr(first,s.find_last_not_of(L" ")-first+1);
}
inline bool year(const wstring &s){
    return s.size()==4 && s.find_first_not_of(L"0123456789")==s.npos && s>=L"1900" && s<=L"2099";
}
inline unsigned sample_rate(const wstring &s){
    for(auto rate:{44100,48000,88200,96000,176400,192000,352800,384000}){
        auto khz=std::to_wstring(rate/1000);
        if(rate%1000)khz+=L"."+std::to_wstring(rate%1000/100);
        if(s==khz || s==khz+L"khz" || s==std::to_wstring(rate) || s==std::to_wstring(rate)+L"hz")return rate;
    }
    return 0;
}

// Interpret only explicit annotations, never words inside an artist or album title.
inline bool annotation(wstring group,Hints &result){
    Hints h=result;
    for(auto &c:group){
        if(c>=L'A' && c<=L'Z')c+=L'a'-L'A';
        if(wcschr(L"-_+,;",c))c=L' ';
    }
    std::wistringstream words(group);
    wstring word,previous;
    unsigned bits=0;
    bool matched=false;
    while(words>>word){
        if(year(word))h.year.add(word);
        else if(word==L"japan" || word==L"japanese" || word==L"jp" || word==L"jpn")h.country.add(L"Japan");
        else if(word==L"usa" || word==L"us")h.country.add(L"US");
        else if(word==L"uk" || word==L"gb")h.country.add(L"UK");
        else if(word==L"eu" || word==L"europe")h.country.add(L"Europe");
        else if(word==L"germany" || word==L"german" || word==L"de")h.country.add(L"Germany");
        else if((word==L"press" || word==L"pressing") && (previous==L"first" || previous==L"1st"))h.edition.add(L"First press");
        else if(word==L"remastered" || word==L"remaster")h.edition.add(L"Remaster");
        else if(word==L"reissue")h.edition.add(L"Reissue");
        else if(word==L"deluxe")h.edition.add(L"Deluxe");
        else if(word==L"sacd")h.medium.add(L"SACD");
        else if(word==L"lp" || word==L"vinylrip" || medium_words(word.c_str())==SOURCE_VINYL)h.medium.add(L"Vinyl");
        else if(medium_words(word.c_str())==SOURCE_CD)h.medium.add(L"CD");
        else if(word==L"16" || word==L"16bit" || word==L"24" || word==L"24bit" || word==L"32" || word==L"32bit"){
            bits=10*(word[0]-L'0')+word[1]-L'0';
            continue;
        }else if(bits && word==L"bit")continue;
        else if(bits && sample_rate(word))h.audio.add(rabbit_quality(bits,sample_rate(word),false));
        else if(word==L"first" || word==L"1st"){previous=word;bits=0;continue;}
        else if(word!=L"edition" && word!=L"rip" && word!=L"flac" && word!=L"khz" && word!=L"hz")return false;
        matched=true;bits=0;previous=word;
    }
    if(matched)result=std::move(h);
    return matched;
}

inline Hints parse(wstring name){
    Hints h;
    if(name.size()>255 || name.find_first_of(L"/:@")!=name.npos || !copyable_label(name.c_str()))return h;
    name=trim(name);
    while(!name.empty()){
        if(!wcschr(L"])}",name.back())){
            auto dash=name.rfind(L" - ");
            if(dash==name.find(L" - ") || !annotation(name.substr(dash+3),h))break;
            name=trim(name.substr(0,dash));
            continue;
        }
        auto pos=name.find_last_of(L"[({");
        if(pos==name.npos || (name[pos]==L'('?L')':name[pos]==L'['?L']':L'}')!=name.back())return {};
        if(!annotation(name.substr(pos+1,name.size()-pos-2),h))break;
        name=trim(name.substr(0,pos));
    }
    auto sep=name.find(L" - ");
    if(sep==name.npos)return h;
    auto artist=trim(name.substr(0,sep)),album=trim(name.substr(sep+3));
    if(album.size()>7 && album.compare(4,3,L" - ")==0 && year(album.substr(0,4))){
        h.year.add(album.substr(0,4));
        album=trim(album.substr(7));
    }
    if(!artist.empty() && !album.empty() && album.find(L" - ")==album.npos &&
       copyable_label(artist.c_str()) && copyable_label(album.c_str())){
        h.artist=artist;h.album=album;
    }
    return h;
}

// Subsonic paths are data only. Keep canonical facts, never server-supplied
// folder text, filenames, URLs or parent directories in the hint cache.
inline wstring server_summary(const wstring &path){
    if(path.size()>4096 || path.find_first_of(L"@?=#")!=path.npos || path.find(L"://")!=path.npos)return {};
    auto end=path.find_last_of(L"/\\");
    if(end==path.npos || !end || end+1==path.size())return {};
    auto prev=path.find_last_of(L"/\\",end-1);
    auto start=prev==path.npos?0:prev+1;
    return parse(path.substr(start,end-start)).summary();
}
}
