// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "metadata_results.h"
#include "book_timeline.h"
#include <map>
#include <set>
#include <cmath>

namespace shelf {
using std::string;
using forge_lookup::Json;
using forge_lookup::field;
using forge_lookup::array;
using Object=picojson::object;
inline string str(const Json &v,const char *name){
    const auto &s=field(v,name);
    if(!s.is<string>())return {};
    const auto &value=s.get<string>();
    return value.find('\0')==string::npos?value:string{};
}
inline double num(const Json &v,const char *name){
    const auto &n=field(v,name);
    return n.is<double>() && std::isfinite(n.get<double>())?n.get<double>():-1;
}
inline bool identifier(const string &s){
    return !s.empty() && s.size()<=100 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos;
}
inline bool endpoint(const string &s){
    if(s.size()>512 || s.compare(0,8,"https://"))return false;
    auto end=s.find('/',8);
    string authority=s.substr(8,end-8);
    if(authority.empty() || authority.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]")!=string::npos)return false;
    if(end==string::npos)return true;
    string prefix=s.substr(end);
    return prefix.find_first_not_of("/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos &&
        prefix.find("//")==string::npos && prefix.back()!='/';
}
struct Edition {
    string item,ino,extension,asin;
    uint64_t size=0,modified=0;
    unsigned duration=0;
    bool same(const Edition &v)const{
        return item==v.item && ino==v.ino && extension==v.extension && size==v.size &&
               modified==v.modified && duration==v.duration && asin==v.asin;
    }
    bool fits(unsigned ms,uint64_t bytes)const{
        return ms && size==bytes && std::abs((int)duration-(int)ms)<=1500;
    }
};
inline bool edition(const Json &item,const string &id,Edition &out){
    if(!identifier(id) || str(item,"id")!=id || str(item,"mediaType")!="book")return false;
    const auto &media=field(item,"media");
    const auto &files=array(media,"audioFiles");
    if(files.size()!=1)return false;
    const auto &file=files.front(),&meta=field(file,"metadata");
    string ext=str(meta,"ext"),ino=str(file,"ino"),asin=str(field(media,"metadata"),"asin");
    for(char &c:ext)if(c>='A' && c<='Z')c+='a'-'A';
    double secs=num(file,"duration"),size=num(meta,"size"),mtime=num(meta,"mtimeMs");
    if(!identifier(ino) || (ext!=".m4b" && ext!=".m4a") || size<=0 || size>17179869184.0 ||
       secs<1 || secs>604800 || mtime<=0 || mtime>9e15 || asin.size()>100)return false;
    out={id,ino,ext,asin,(uint64_t)size,(uint64_t)mtime,(unsigned)std::llround(secs*1000)};
    return true;
}
struct Progress {
    unsigned ms=0;
    uint64_t stamp=0;
    bool finished=false;
    bool matches(const Progress &p)const{return ms==p.ms && finished==p.finished;}
    bool operator==(const Progress &p)const{return stamp==p.stamp && matches(p);}
};
inline bool progress(const Json &doc,const Edition &ed,Progress &p){
    double t=num(doc,"currentTime"),stamp=num(doc,"lastUpdate"),duration=num(doc,"duration");
    const auto &done=field(doc,"isFinished");
    if(str(doc,"libraryItemId")!=ed.item || !done.is<bool>() || t<0 || t*1000>ed.duration+1500 ||
       stamp<=0 || stamp>9e15 || (duration>0 && std::abs(duration*1000-ed.duration)>1500))return false;
    p={std::min(ed.duration,(unsigned)std::llround(t*1000)),(uint64_t)stamp,done.get<bool>()};
    return true;
}
// Only compare revisions from the same server. PC wall time and the furthest
// position are both unreliable after an offline seek or intentional rewind.
enum class Plan { Pull,Push,Same,Conflict,Accepted };
struct Journal {
    Progress base,local;
    uint64_t frames=0;
    bool dirty=false,sending=false;
    Plan plan(const Progress &remote)const{
        if(sending && remote.matches(local) && !(remote==base))return Plan::Accepted;
        if(remote==base)return dirty?Plan::Push:Plan::Same;
        if(!dirty)return Plan::Pull;
        return Plan::Conflict;
    }
    void accept(const Progress &p){
        base=local=p;dirty=sending=false;frames=0;
    }
};
using Marks=std::map<unsigned,string>;
inline bool bookmarks(const Json &v,const Edition &ed,Marks &out){
    if(!field(v,"bookmarks").is<picojson::array>())return false;
    Marks next;
    for(const auto &m:array(v,"bookmarks")){
        if(str(m,"libraryItemId")!=ed.item)continue;
        double t=num(m,"time");
        string title=str(m,"title");
        if(t<0 || std::floor(t)!=t || t*1000>=ed.duration || title.empty() || title.size()>256 ||
           !next.emplace((unsigned)t,title).second || next.size()>BOOK_MARKS)return false;
    }
    out=std::move(next);return true;
}
inline string label(const Marks &marks,unsigned t){
    auto it=marks.find(t);return it==marks.end()?string{}:it->second;
}
// Missing keys are deletions. Independent changes on different seconds merge.
inline bool merge(const Marks &base,const Marks &local,const Marks &remote,Marks &result,int prefer=0){
    std::set<unsigned> times;
    for(auto m:{&base,&local,&remote})for(auto &entry:*m)times.insert(entry.first);
    Marks next;
    for(auto t:times){
        string before=label(base,t),pc=label(local,t),phone=label(remote,t);
        bool conflict=pc!=phone && pc!=before && phone!=before;
        if(conflict && !prefer)return false;
        string chosen=(conflict?prefer==1:pc!=before)?pc:phone;
        if(!chosen.empty())next[t]=chosen;
    }
    if(next.size()>BOOK_MARKS)return false;
    result=std::move(next);return true;
}
}
