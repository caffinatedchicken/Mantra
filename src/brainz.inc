// SPDX-License-Identifier: GPL-3.0-or-later
#include "brainz_retry.h"
static bool brainz_json(const wchar_t *host,const wstring &path,picojson::value &doc,wstring &message,BrainzBusy *busy=nullptr){
    Request r;
    r.session.h=WinHttpOpen(L"MANTRA/0.47 (https://github.com/caffinatedchicken/Mantra)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
    message=wstring(L"Could not reach ")+host+L". Try again later.";
    if(!r.session.h)return false;
    WinHttpSetTimeouts(r.session.h,5000,7000,7000,10000);
    r.conn.h=WinHttpConnect(r.session.h,host,443,0);
    if(!r.conn.h)return false;
    r.req.h=WinHttpOpenRequest(r.conn.h,L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE);
    DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!r.req.h || !WinHttpSetOption(r.req.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects)) ||
       !WinHttpSendRequest(r.req.h,L"Accept: application/json",-1,nullptr,0,0,0) || !WinHttpReceiveResponse(r.req.h,nullptr))return false;
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(r.req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr))return false;
    if(busy && (status==503 || status==429)){
        busy->status=status;
        wchar_t value[128]{};DWORD bytes=sizeof(value);
        if(WinHttpQueryHeaders(r.req.h,WINHTTP_QUERY_CUSTOM,L"Retry-After",value,&bytes,nullptr))
            busy->retry_after=value;
    }
    if(status!=200){message=wstring(host)+L" returned HTTP "+std::to_wstring(status)+L". Try again later.";return false;}
    string body;char chunk[8192];DWORD n=0;
    do{
        if(!WinHttpReadData(r.req.h,chunk,sizeof(chunk),&n) || body.size()+n>1024*1024)return false;
        body.append(chunk,n);
    }while(n);
    if(!picojson::parse(doc,body).empty()){message=wstring(host)+L" returned an unreadable response.";return false;}
    return true;
}
static string brainz_field(const picojson::value &row,const string &key){
    auto &v=row.get(key);return v.is<string>()?v.get<string>():string{};
}
static bool musicbrainz_json(const wstring &path,picojson::value &doc,wstring &message){
    static std::mutex gate;static ULONGLONG next=0;
    std::lock_guard<std::mutex> lock(gate);
    return retry_musicbrainz([&](BrainzBusy &busy){
        auto now=GetTickCount64();if(now<next)Sleep((DWORD)(next-now));
        next=GetTickCount64()+1100;
        return brainz_json(L"musicbrainz.org",path,doc,message,&busy);
    },[](unsigned ms){Sleep(ms);});
}
static string resolve_artist(const wstring &artist,wstring &message){
    static std::mutex guard;static std::map<wstring,string> ids;
    std::lock_guard<std::mutex> lock(guard);
    auto name=normal(artist);auto known=ids.find(name);if(known!=ids.end())return known->second;
    string query="artist:\"";
    for(char c:utf8(artist)){if(c=='"' || c=='\\')query+='\\';query+=c;}query+='"';
    picojson::value doc;
    if(!musicbrainz_json(L"/ws/2/artist/?fmt=json&limit=5&query="+wide(encoded(query)),doc,message))return {};
    message=L"No matching artist found on MusicBrainz.";
    if(!doc.is<picojson::object>() || !doc.get("artists").is<picojson::array>())return {};
    for(auto &row:doc.get("artists").get<picojson::array>()){
        if(!row.is<picojson::object>() || normal(wide(brainz_field(row,"name")))!=name)continue;
        auto id=brainz_field(row,"id");
        if(id.size()!=36 || id.find_first_not_of("0123456789abcdefABCDEF-")!=string::npos)continue;
        if(ids.size()>=512)ids.clear();
        ids[name]=id;return id;
    }
    return {};
}
// Release titles are a separate selection basis when listen counts are unavailable.
static void musicbrainz_singles(const string &id,Result &out){
    auto query="arid:"+id+" AND primarytype:single AND status:official";
    picojson::value doc;
    if(!musicbrainz_json(L"/ws/2/release/?fmt=json&limit=100&query="+wide(encoded(query)),doc,out.message))return;
    if(!doc.is<picojson::object>() || !doc.get("releases").is<picojson::array>()){
        out.message=L"Unexpected MusicBrainz singles response.";return;
    }
    std::set<wstring> seen;
    for(const auto &row:doc.get("releases").get<picojson::array>()){
        if(!row.is<picojson::object>() || brainz_field(row,"status")!="Official")continue;
        auto name=wide(brainz_field(row,"title"));
        if(!name.empty() && name.size()<=512 && seen.insert(normal(name)).second)out.names.push_back(name);
    }
    out.singles=!out.names.empty();
    out.message=out.singles?L"MusicBrainz singles":L"No listen ranking or official singles available.";
}
static void brainz_lookup(const wstring &artist,Result &out,bool top){
    auto id=resolve_artist(artist,out.message);if(id.empty())return;
    auto host=top?L"api.listenbrainz.org":L"labs.api.listenbrainz.org";
    auto path=top?L"/1/popularity/top-recordings-for-artist/":L"/similar-artists/json?algorithm=session_based_days_7500_session_300_contribution_5_threshold_10_limit_100_filter_True_skip_30&artist_mbids=";
    picojson::value doc;if(!brainz_json(host,wstring(path)+wide(id),doc,out.message)){
        if(top)musicbrainz_singles(id,out);
        return;
    }
    if(!doc.is<picojson::array>()){out.message=L"Unexpected ListenBrainz response.";return;}
    std::set<wstring> seen;
    for(auto &row:doc.get<picojson::array>()){
        if(!row.is<picojson::object>())continue;
        auto name=wide(brainz_field(row,top?"recording_name":"name"));
        if(name.empty() || name.size()>512 || !seen.insert(normal(name)).second)continue;
        out.names.push_back(name);if(out.names.size()>=(top?100u:20u))break;
    }
    if(top && out.names.empty()){musicbrainz_singles(id,out);return;}
    out.message=out.names.empty()?L"No ListenBrainz results for this artist.":L"ListenBrainz · Select an artist to see your albums.";
}
