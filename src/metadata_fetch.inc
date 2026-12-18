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
    job.message=L"Invalid release ID.";
    for(int hop=0;hop<3 && !route.path.empty() && !job.policy.cancelled;++hop){
        Request req;
        const wstring service=hop?L"Internet Archive":L"Cover Art Archive";
        if(!req.open(wide(route.host).c_str(),443,wide(route.path).c_str(),nullptr,&job.policy)){
            job.message=service+L" unavailable or blocked.";return;
        }
        if(req.status==302 || req.status==307){
            auto destination=req.cover_location();
            if(route.next(req.status,utf8(destination)))continue;
            job.message=service+(destination.empty()?L" returned no usable destination.":L" returned an unapproved destination.");return;
        }
        if(req.status!=200){
            job.message=service+L" returned HTTP "+std::to_wstring(req.status);
            if(req.status==404)job.message+=hop?L". Thumbnail missing. Try another edition.":L". No front cover for this edition. Try another release.";
            else if(req.status==429 || req.status>=500)job.message+=L". Try again later.";
            return;
        }
        constexpr size_t limit=2*1024*1024;
        job.message=L"Cover exceeds the 2 MiB limit.";
        if(req.length>(long long)limit)return;
        BYTE chunk[16384];DWORD got=0;
        do{
            if(job.policy.cancelled || !req.read(chunk,sizeof(chunk),&got)){
                job.message=L"Cover download interrupted.";return;
            }
            if(job.bytes.size()+got>limit)return;
            job.bytes.insert(job.bytes.end(),chunk,chunk+got);
        }while(got);
        if(req.length>=0 && job.bytes.size()!=(size_t)req.length){
            job.message=L"Incomplete cover download.";return;
        }
        if(metadata_archive::decode(job.thumbnail,true,job.bytes))
            job.message=L"Cover Art Archive · Save only if you have permission to keep a local copy.";
        else job.message=L"The downloaded cover could not be read as a JPEG.";
        return;
    }
}
