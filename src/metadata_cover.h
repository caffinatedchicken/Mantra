// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "metadata_results.h"

namespace forge_lookup {
inline bool digits(const string &s,size_t max){
    return !s.empty() && s.size()<=max && s.find_first_not_of("0123456789")==s.npos;
}
struct CoverRoute {
    string host="coverartarchive.org",path,id,file;
    explicit CoverRoute(const string &release):id(release){
        if(mbid(id))path="/release/"+id+"/front-500";
    }
    // No generic redirect handler. Reconstruct only the CAA thumbnail for
    // this release, then the identical file on a numbered IA storage node.
    bool next(unsigned status,const string &location){
        if(path.empty() || location.size()>512 || location.compare(0,8,"https://"))return false;
        auto slash=location.find('/',8);
        if(slash==string::npos)return false;
        string server=location.substr(8,slash-8),target=location.substr(slash);
        const string item="mbid-"+id;
        if(host=="coverartarchive.org" && status==307 && server=="archive.org"){
            auto prefix="/download/"+item+"/"+item+"-";
            const string tail="_thumb500.jpg";
            if(target.size()<=prefix.size()+tail.size() || target.compare(0,prefix.size(),prefix) ||
               target.compare(target.size()-tail.size(),tail.size(),tail))return false;
            auto n=target.substr(prefix.size(),target.size()-prefix.size()-tail.size());
            if(!digits(n,20))return false;
            file=item+"/"+item+"-"+n+tail;
            host="archive.org";path="/download/"+file;
            return true;
        }
        if(host!="archive.org" || (status!=302 && status!=307) || file.empty())return false;
        auto dot=server.find('.');
        if(dot==string::npos || dot<5 || (server.substr(0,2)!="ia" && server.substr(0,2)!="dn") ||
           !digits(server.substr(2,dot-2),8))return false;
        auto domain=server.substr(dot);
        if(domain!=".us.archive.org" && domain!=".ca.archive.org")return false;
        auto end=target.find('/',1);
        if(end==string::npos || !digits(target.substr(1,end-1),3))return false;
        auto expected=target.substr(0,end)+"/items/"+file;
        if(target!=expected)return false;
        host=server;path=expected;return true;
    }
};
}
