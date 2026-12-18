// SPDX-License-Identifier: GPL-3.0-or-later
static bool brainz_json(const wchar_t *host,const wstring &path,picojson::value &doc,wstring &message,BrainzBusy *busy=nullptr,const MetadataPolicy *policy=nullptr){
    Request r;
    message=wstring(L"Could not reach ")+host+L". Try again later.";
    if(!r.open(host,443,path.c_str(),nullptr,policy)){
        if(r.proxy)message=r.failure();
        return false;
    }
    auto status=r.status;
    if(busy && retryable_musicbrainz_status(status)){
        busy->status=status;busy->retry_after=r.retry_after;
    }
    if(status!=200){message=wstring(host)+L" returned HTTP "+std::to_wstring(status)+L". Try again later.";return false;}
    string body;char chunk[8192];DWORD n=0;
    do{
        if((policy && policy->cancelled) || !r.read(chunk,sizeof(chunk),&n) || body.size()+n>1024*1024)return false;
        body.append(chunk,n);
    }while(n);
    if(!forge_lookup::bounded_json(body,doc)){message=wstring(host)+L" returned an unreadable response.";return false;}
    return true;
}
static string brainz_field(const picojson::value &row,const string &key){
    auto &v=row.get(key);return v.is<string>()?v.get<string>():string{};
}
static bool musicbrainz_json(const wstring &path,picojson::value &doc,wstring &message,const MetadataPolicy *policy=nullptr){
    static std::mutex gate;static ULONGLONG next=0;
    std::lock_guard<std::mutex> lock(gate);
    return retry_musicbrainz([&](BrainzBusy &busy){
        if(policy && policy->cancelled)return false;
        auto now=GetTickCount64();if(now<next)Sleep((DWORD)(next-now));
        next=GetTickCount64()+1100;
        return brainz_json(L"musicbrainz.org",path,doc,message,&busy,policy);
    },[](unsigned ms){Sleep(ms);});
}
