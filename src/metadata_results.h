// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <cwctype>
#include <vector>
#include <algorithm>
#include <cmath>
#include "../third_party/picojson/picojson.h"
#include "now_fields.h"

namespace forge_lookup {
using std::string;
using std::wstring;
using Json=picojson::value;
enum class Provider { MusicBrainz, Wikipedia, Cover };
struct Result {
    string label,text,release,artist_id,photo;
};
using Results=std::vector<Result>;

inline bool public_name(const wstring &s){
    if(s.size()>160 || s.find_first_not_of(L" ")==s.npos || !copyable_label(s.c_str()) ||
       s.find_first_of(L"@#%")!=s.npos || s.find(L'/')!=s.npos)return false;
    wstring lower;
    for(auto c:s){
        if(!c || c<32 || c==127 || (c>=0x202a && c<=0x202e))return false;
        lower+=std::towlower(c);
    }
    for(auto word:{L"bearer ",L"password:",L"token:",L"api_key",L"apikey",L"localhost:",L"www."})
        if(lower.find(word)!=lower.npos)return false;
    return true;
}
inline bool mbid(const string &s){
    if(s.size()!=36)return false;
    for(size_t i=0;i<36;i++){
        char c=s[i];
        if(i==8 || i==13 || i==18 || i==23){if(c!='-')return false;}
        else if(!(c>='0' && c<='9') && !(c>='a' && c<='f'))return false;
    }
    return true;
}
inline string phrase(const string &s){
    string out="\"";
    for(char c:s){if(c=='"' || c=='\\')out+='\\';out+=c;}
    return out+'"';
}
inline string query(Provider p,bool artist,const string &credit,const string &title){
    if(p==Provider::Wikipedia)return artist?credit+" music":title+" "+credit+" album";
    if(artist)return "artist:"+phrase(credit);
    return "release:"+phrase(title)+(credit.empty()?string{}:" AND artist:"+phrase(credit));
}

// picojson is recursive. Bound nesting before passing any provider body to it.
inline bool bounded_json(const string &body,Json &doc,size_t limit=1024*1024){
    if(body.empty() || body.size()>limit)return false;
    unsigned depth=0;bool quoted=false,escape=false;
    for(char c:body){
        if(escape){escape=false;continue;}
        if(quoted && c=='\\'){escape=true;continue;}
        if(c=='"'){quoted=!quoted;continue;}
        if(quoted)continue;
        if(c=='{' || c=='['){if(++depth>48)return false;}
        if(c=='}' || c==']'){if(!depth)return false;--depth;}
    }
    if(depth || quoted)return false;
    string error;
    auto end=picojson::parse(doc,body.begin(),body.end(),&error);
    return error.empty() && std::all_of(end,body.end(),[](char c){return c==' ' || c=='\r' || c=='\n' || c=='\t';});
}
inline const Json &field(const Json &v,const char *name){
    static const Json empty;
    return v.is<picojson::object>()?v.get(name):empty;
}
inline const picojson::array &array(const Json &v,const char *name){
    static const picojson::array empty;
    auto &a=field(v,name);
    return a.is<picojson::array>()?a.get<picojson::array>():empty;
}
inline string plain(const Json &v,const char *key,size_t max=240){
    auto &f=field(v,key);
    if(!f.is<string>())return {};
    auto &s=f.get<string>();
    if(s.size()>max)return {};
    for(unsigned char c:s)if(c<32 && (max<=240 || (c!='\n' && c!='\r' && c!='\t')))return {};
    return s;
}
inline string number(const Json &v,const char *key){
    auto &n=field(v,key);
    if(!n.is<double>())return {};
    double d=n.get<double>();
    return d>0 && d<=9007199254740991. && d==std::floor(d)?std::to_string((long long)d):string{};
}
inline void append(string &out,const string &value,const char *sep="   ·   "){
    if(!value.empty()){if(!out.empty())out+=sep;out+=value;}
}
inline Results musicbrainz(const Json &doc,bool artist){
    Results rows;
    for(auto &item:array(doc,artist?"artists":"releases")){
        auto id=plain(item,"id"),title=plain(item,artist?"name":"title");
        if(!mbid(id) || title.empty())continue;
        string label=title,details;
        if(artist){
            append(label,plain(item,"disambiguation"));
            append(label,plain(item,"type"));append(label,plain(item,"country"));
            auto &life=field(item,"life-span");
            auto start=plain(life,"begin"),end=plain(life,"end");
            append(label,start);
            append(details,plain(field(item,"begin-area"),"name"));
            if(!end.empty())append(details,"Ended "+end);
        }else{
            string names,formats,labels;
            for(auto &c:array(item,"artist-credit")){
                auto name=plain(c,"name");
                if(name.empty())name=plain(field(c,"artist"),"name");
                append(names,name,", ");if(names.size()>300)break;
            }
            if(!names.empty())label=names+" — "+title;
            append(label,plain(item,"date"));append(label,plain(item,"country"));
            for(auto &m:array(item,"media")){
                append(formats,plain(m,"format")," + ");if(formats.size()>100)break;
            }
            append(label,formats);
            for(auto &entry:array(item,"label-info")){
                string line=plain(field(entry,"label"),"name");
                append(line,plain(entry,"catalog-number")," ");
                append(labels,line,", ");if(labels.size()>300)break;
            }
            append(label,labels);append(details,plain(item,"disambiguation"));
            append(details,plain(item,"status"));
            auto barcode=plain(item,"barcode");
            if(!barcode.empty())append(details,"Barcode "+barcode);
            auto count=number(item,"track-count");
            if(!count.empty())append(details,count+" tracks");
            auto group=plain(field(item,"release-group"),"id");
            if(mbid(group))append(details,"Release group  https://musicbrainz.org/release-group/"+group,"\r\n");
        }
        auto text=label;
        append(text,details,"\r\n");
        text+="\r\n\r\nMusicBrainz  https://musicbrainz.org/"+string(artist?"artist/":"release/")+id;
        rows.push_back({label,text,artist?string{}:id,artist?id:string{},{}});
        if(rows.size()==25)break;
    }
    return rows;
}
inline Results wikipedia(const Json &doc){
    Results rows;
    for(auto &page:array(field(doc,"query"),"pages")){
        auto title=plain(page,"title"),extract=plain(page,"extract",32000),rev=number(page,"lastrevid");
        auto &props=field(page,"pageprops");
        if(rev.empty() || title.empty() || extract.empty() || (props.is<picojson::object>() && props.contains("disambiguation")))continue;
        string text=title+"\r\n\r\n";
        for(auto c:extract){if(c=='\n')text+='\r';if(c!='\r')text+=c;}
        text+="\r\n\r\nIntroduction excerpt, plain text · English Wikipedia contributors\r\nhttps://en.wikipedia.org/w/index.php?oldid="+rev+
              "\r\nCC BY-SA 4.0 · https://creativecommons.org/licenses/by-sa/4.0/";
        rows.push_back({title,text,{},{},plain(page,"pageimage")});
        if(rows.size()==5)break;
    }
    return rows;
}
}
