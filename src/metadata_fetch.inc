// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside forge_lookup. Fixture tests replace the network and image decoder.
struct Job {
    MetadataPolicy policy;
    bool artist=false,saving=false,saved=false;
    Provider provider=Provider::MusicBrainz;
    Results rows;
    wstring message;
    std::vector<BYTE> bytes;
    metadata_archive::Entry thumbnail;
    std::atomic<bool> done{false};
};

static void search(Job &job,const string &terms){
    // Serialize cache misses within a provider, independently of playback.
    struct Cached {ULONGLONG until;Results rows;};
    struct Cache {std::mutex guard;std::map<string,Cached> items;};
    static Cache mb,wiki;
    bool isMB=job.provider==Provider::MusicBrainz;
    auto &cache=isMB?mb:wiki;
    std::lock_guard<std::mutex> lock(cache.guard);
    if(job.policy.cancelled)return;
    auto key=(job.artist?"artist:":"release:")+terms;
    auto now=GetTickCount64();
    for(auto i=cache.items.begin();i!=cache.items.end();){
        if(i->second.until<=now)i=cache.items.erase(i);else ++i;
    }
    auto hit=cache.items.find(key);
    if(hit!=cache.items.end()){job.rows=hit->second.rows;return;}
    Json doc;
    if(isMB){
        wstring route=job.artist?L"/ws/2/artist/":L"/ws/2/release/";
        if(!rabbit::musicbrainz_json(route+L"?fmt=json&limit=25&query="+wide(encoded(terms)),doc,job.message,&job.policy))return;
        job.rows=musicbrainz(doc,job.artist);
    }else{
        wstring route=L"/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrnamespace=0&gsrlimit=5"
                      L"&prop=extracts%7Cinfo%7Cpageprops&explaintext=1&exintro=1&exlimit=5&gsrsearch="+wide(encoded(terms));
        if(!rabbit::brainz_json(L"en.wikipedia.org",route,doc,job.message,nullptr,&job.policy))return;
        if(doc.is<picojson::object>() && doc.contains("error")){job.message=L"Wikipedia rejected this search.";return;}
        job.rows=wikipedia(doc);
    }
    if(job.policy.cancelled)return;
    job.message.clear();
    if(job.rows.empty()){job.message=L"No matches. Try editing the names above.";return;}
    if(cache.items.size()>=24)cache.items.erase(cache.items.begin());
    cache.items[key]={GetTickCount64()+600000,job.rows};
}
static void cover(Job &job,const string &release){
    CoverRoute route(release);
    job.message=L"No front cover available for this release.";
    for(int hop=0;hop<3 && !route.path.empty() && !job.policy.cancelled;++hop){
        Request req;
        if(!req.open(wide(route.host).c_str(),443,wide(route.path).c_str(),nullptr,&job.policy)){
            job.message=L"Cover request unavailable or blocked.";return;
        }
        if(req.status==302 || req.status==307){
            if(route.next(req.status,utf8(req.cover_location())))continue;
            job.message=L"Cover destination rejected.";return;
        }
        constexpr size_t limit=2*1024*1024;
        if(req.status!=200 || req.length>(long long)limit)return;
        BYTE chunk[16384];DWORD got=0;
        do{
            if(job.policy.cancelled || !req.read(chunk,sizeof(chunk),&got) || job.bytes.size()+got>limit)return;
            job.bytes.insert(job.bytes.end(),chunk,chunk+got);
        }while(got);
        if(req.length>=0 && job.bytes.size()!=(size_t)req.length)return;
        if(metadata_archive::decode(job.thumbnail,true,job.bytes))
            job.message=L"Cover Art Archive · Save only if you have permission to keep a local copy.";
        return;
    }
}
