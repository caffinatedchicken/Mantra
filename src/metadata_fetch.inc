// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside forge_lookup. Fixture tests replace the network and image decoder.
struct Job {
    MetadataPolicy policy;
    bool artist=false,saving=false,saved=false;
    Provider provider=Provider::MusicBrainz;
    Results rows;
    wstring message;
    string credit;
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
                      L"&prop=extracts%7Cinfo%7Cpageprops";
        if(job.artist)route+=L"%7Cpageimages&piprop=name&pilicense=free&pilimit=5";
        route+=L"&explaintext=1&exintro=1&exlimit=5&gsrsearch="+wide(encoded(terms));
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
static void receive_image(Job &job,Request &req){
    constexpr size_t limit=2*1024*1024;
    job.message=L"Image exceeds the 2 MiB limit.";
    if(req.length>(long long)limit)return;
    BYTE chunk[16384];DWORD got=0;
    do{
        if(job.policy.cancelled || !req.read(chunk,sizeof(chunk),&got)){
            job.message=L"Image download interrupted.";return;
        }
        if(job.bytes.size()+got>limit)return;
        job.bytes.insert(job.bytes.end(),chunk,chunk+got);
    }while(got);
    if(req.length>=0 && job.bytes.size()!=(size_t)req.length){
        job.message=L"Incomplete image download.";return;
    }
    if(job.policy.cancelled)return;
    if((!job.credit.empty() && !credit_photo(job.bytes,job.credit)) ||
       !metadata_archive::decode(job.thumbnail,true,job.bytes)){
        job.message=L"The downloaded image could not be read as a JPEG.";return;
    }
    job.message=job.artist?L"Wikimedia Commons · Check the photo and credit before saving.":
        L"Cover Art Archive · Save only if you have permission to keep a local copy.";
}
static void cover(Job &job,const string &release){
    CoverRoute route(release);
    job.message=L"Invalid release ID.";
    for(int hop=0;hop<3 && !route.path.empty() && !job.policy.cancelled;++hop){
        Request req;
        const wstring service=hop?L"Internet Archive":L"Cover Art Archive";
        if(!req.open(wide(route.host).c_str(),443,wide(route.path).c_str(),nullptr,&job.policy)){
            job.message=req.proxy?req.failure():service+L" unavailable or blocked.";return;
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
        receive_image(job,req);
        return;
    }
}
static void portrait(Job &job,const string &match){
    Json doc;
    string file=match;
    if(mbid(match)){
        if(!rabbit::musicbrainz_json(L"/ws/2/artist/"+wide(match)+L"?fmt=json&inc=url-rels",doc,job.message,&job.policy))return;
        auto id=wikidata_id(doc);
        if(id.empty()){job.message=L"No Wikidata link. Try Search Wikipedia.";return;}
        if(job.policy.cancelled || !rabbit::brainz_json(L"www.wikidata.org",
            L"/w/api.php?action=wbgetclaims&format=json&property=P18&entity="+wide(id),doc,job.message,nullptr,&job.policy))return;
        file=artist_file(doc);
    }
    if(!photo_name(file)){job.message=L"No JPEG photo for this result.";return;}
    wstring path=L"/w/api.php?action=query&format=json&formatversion=2&prop=imageinfo&iiprop=url%7Cextmetadata%7Cmime"
        L"&iiurlwidth=500&iiextmetadatafilter=Artist%7CLicenseShortName%7CLicenseUrl&titles="+wide(encoded("File:"+file));
    if(job.policy.cancelled || !rabbit::brainz_json(L"commons.wikimedia.org",path,doc,job.message,nullptr,&job.policy))return;
    job.message=L"Commons did not return this file.";
    auto &pages=array(field(doc,"query"),"pages");
    if(pages.size()!=1)return;
    auto &images=array(pages.front(),"imageinfo");
    if(images.size()!=1)return;
    if(plain(images.front(),"mime")!="image/jpeg"){job.message=L"Commons file is not a JPEG.";return;}
    auto url=plain(images.front(),"thumburl",2048);
    if(url.empty()){job.message=L"Commons did not provide a thumbnail.";return;}
    auto route=photo_route(url,file);
    if(!route.host){job.message=L"Unapproved Commons thumbnail address or filename.";return;}
    auto &meta=field(images.front(),"extmetadata");
    auto author=photo_author(meta),license=photo_license(meta);
    if(license.empty() || author.empty()){job.message=L"Missing credit or unsupported photo license.";return;}
    job.credit="Photo (thumbnail) - "+author+" - "+license+" - https://commons.wikimedia.org/wiki/File:"+encoded(file);
    Request req;
    if(job.policy.cancelled || !req.open(route.host,443,wide(route.path).c_str(),nullptr,&job.policy)){
        job.message=req.proxy?req.failure():L"Wikimedia image unavailable or blocked.";return;
    }
    if(req.status!=200){job.message=L"Wikimedia image returned HTTP "+std::to_wstring(req.status);return;}
    receive_image(job,req);
}
