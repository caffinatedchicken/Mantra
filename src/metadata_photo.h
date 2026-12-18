// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "metadata_cover.h"

namespace forge_lookup {
inline string wikidata_id(const Json &doc){
    const string base="https://www.wikidata.org/wiki/Q";
    string id;
    for(auto &rel:array(doc,"relations")){
        if(plain(rel,"type")!="wikidata" || field(rel,"ended").evaluate_as_boolean())continue;
        auto url=plain(field(rel,"url"),"resource");
        if(url.compare(0,base.size(),base) || !digits(url.substr(base.size()),12))continue;
        auto q=url.substr(base.size()-1);
        if(!id.empty() && id!=q)return {};
        id=q;
    }
    return id;
}
inline string artist_file(const Json &doc){
    for(auto rank:{"preferred","normal"}){
        for(auto &claim:array(field(doc,"claims"),"P18")){
            auto &snak=field(claim,"mainsnak");
            if(plain(claim,"rank")==rank && plain(snak,"datatype")=="commonsMedia")
                return plain(field(snak,"datavalue"),"value");
        }
    }
    return {};
}
inline bool photo_name(const string &s){
    if(s.size()>240 || s.find_first_of("|#?%/\\:<>[]{}")!=s.npos || s.find("..")!=s.npos)return false;
    string ext;
    for(unsigned char c:s){
        if(c<32 || c==127)return false;
        if(c=='.')ext.clear();
        ext+=char(c>='A' && c<='Z'?c+32:c);
    }
    return ext==".jpg" || ext==".jpeg";
}
// Only a Commons JPEG thumbnail for the selected file. No redirects, queries,
// credentials or encoded path separators. Wikimedia migrated thumbnails to
// thumb.wikimedia.org (T427465). Keep the validated host and path together.
struct PhotoRoute {
    const wchar_t *host=nullptr;
    string path;
};
inline PhotoRoute photo_route(string url,string file){
    const string prefix="/wikipedia/commons/thumb/";
    if(!photo_name(file) || url.size()>2048)return {};
    // Commons imageinfo may append attribution parameters (T439175).
    // Remove only the documented suffixes. Never send a query to the CDN.
    auto query=url.find('?');
    if(query!=string::npos){
        const string tags="?utm_source=commons.wikimedia.org&utm_campaign=imageinfo";
        auto suffix=url.substr(query);
        if(suffix!=tags && suffix!=tags+"&utm_content=thumbnail")return {};
        url.resize(query);
    }
    auto slash=url.find('/',8);
    if(slash==string::npos || url.compare(slash,prefix.size(),prefix))return {};
    auto origin=url.substr(0,slash);
    const wchar_t *host;
    if(origin=="https://thumb.wikimedia.org")host=L"thumb.wikimedia.org";
    else if(origin=="https://upload.wikimedia.org")host=L"upload.wikimedia.org";
    else return {};
    string rest=url.substr(slash+prefix.size());
    const string hex="0123456789abcdefABCDEF";
    if(rest.size()<6 || rest[1]!='/' || rest[0]!=rest[2] || rest[4]!='/' ||
       hex.find(rest[0])==string::npos || hex.find(rest[3])==string::npos)return {};
    auto separator=rest.find('/',5);
    if(separator==string::npos)return {};
    auto leaf=rest.substr(separator+1),name=rest.substr(5,separator-5);
    auto px=leaf.find("px-");
    if(px==string::npos || !digits(leaf.substr(0,px),4) || leaf.substr(px+3)!=name)return {};
    string decoded;
    for(size_t i=0;i<name.size();++i){
        unsigned char c=name[i];
        if(c<33 || c>=127 || c=='?' || c=='#' || c=='\\')return {};
        if(c=='%'){
            if(i+2>=name.size())return {};
            auto hi=hex.find(name[i+1]),lo=hex.find(name[i+2]);
            if(hi==string::npos || lo==string::npos)return {};
            decoded+=char((hi>15?hi-6:hi)*16+(lo>15?lo-6:lo));i+=2;
        }else decoded+=char(c);
    }
    std::replace(file.begin(),file.end(),' ','_');
    if(file!=decoded)return {};
    return {host,url.substr(slash)};
}
inline string photo_author(const Json &meta){
    auto html=plain(field(meta,"Artist"),"value",4096);
    bool tag=false;
    string name;
    for(unsigned char c:html){
        if(c=='<')tag=true;
        else if(c=='>')tag=false;
        else if(!tag)name+=c<32?' ':char(c);
    }
    if(tag || name.size()>400 || name.find_first_not_of(' ')==name.npos)return {};
    return name;
}
inline string photo_license(const Json &meta){
    auto label=plain(field(meta,"LicenseShortName"),"value");
    if(label=="CC0")return "CC0 https://creativecommons.org/publicdomain/zero/1.0/";
    if(label=="Public domain")return label;
    auto supplied=plain(field(meta,"LicenseUrl"),"value");
    if(!supplied.empty() && supplied.back()!='/')supplied+='/';
    for(auto v:{"2.0","2.5","3.0","4.0"}){
        for(string kind:{"by","by-sa"}){
            auto url="https://creativecommons.org/licenses/"+kind+"/"+v+"/";
            if(label==string(kind=="by"?"CC BY ":"CC BY-SA ")+v &&
               supplied==url)return label+" "+url;
        }
    }
    return {};
}

// Store attribution in the same JPEG as a bounded UTF-8 comment. No second
// file to get out of sync on replacement, no changes to imported files.
inline constexpr char credit_tag[]="MANTRA Photo ";
inline bool credit_photo(std::vector<unsigned char> &bytes,const string &credit){
    if(bytes.size()<4 || bytes[0]!=255 || bytes[1]!=216 || bytes[2]!=255 || credit.empty())return false;
    auto payload=credit_tag+credit;
    size_t n=payload.size()+2;
    if(n>2048)return false;
    bytes.insert(bytes.begin()+2,{255,254,(unsigned char)(n>>8),(unsigned char)n});
    bytes.insert(bytes.begin()+6,payload.begin(),payload.end());
    return true;
}
inline string photo_credit(const std::vector<unsigned char> &bytes){
    if(bytes.size()<6 || bytes[0]!=255 || bytes[1]!=216 || bytes[2]!=255 || bytes[3]!=254)return {};
    size_t n=bytes[4]*256+bytes[5];
    if(n<2 || n>2048 || bytes.size()<n+4)return {};
    string text(bytes.begin()+6,bytes.begin()+4+n);
    if(text.compare(0,sizeof(credit_tag)-1,credit_tag))return {};
    for(unsigned char c:text)if(c<32 || c==127)return {};
    return text.substr(sizeof(credit_tag)-1);
}
}
