// SPDX-License-Identifier: GPL-3.0-or-later
namespace shelf {
static const WCHAR links[]=L"Software\\MANTRA\\Audiobooks\\Shelf";
struct Link {
    Edition ed;
    wstring identity,path,accountId;
    string user;
    Journal journal;
    Marks baseline;
    bool initial=true;
};
static Json point(const Progress &p){
    return Json(Object{{"ms",Json(double(p.ms))},{"stamp",Json(double(p.stamp))},{"done",Json(p.finished)}});
}
static bool unpack(const Json &v,Progress &p,unsigned duration){
    auto ms=num(v,"ms"),stamp=num(v,"stamp");
    if(ms<0 || ms>duration || stamp<0 || stamp>9e15 || !field(v,"done").is<bool>())return false;
    p={(unsigned)ms,(uint64_t)stamp,field(v,"done").get<bool>()};return true;
}
static bool persist(const Link &v){
    const auto &e=v.ed;const auto &j=v.journal;
    picojson::array marks;
    for(const auto &m:v.baseline)marks.emplace_back(Object{{"libraryItemId",Json(e.item)},{"time",Json(double(m.first))},{"title",Json(m.second)}});
    auto data=Json(Object{{"v",Json(1.)},{"identity",Json(utf8(v.identity))},{"path",Json(utf8(v.path))},
        {"account",Json(utf8(v.accountId))},{"user",Json(v.user)},{"item",Json(e.item)},{"ino",Json(e.ino)},
        {"ext",Json(e.extension)},{"asin",Json(e.asin)},{"size",Json(double(e.size))},{"modified",Json(double(e.modified))},
        {"duration",Json(double(e.duration))},{"base",point(j.base)},{"pc",point(j.local)},{"dirty",Json(j.dirty)},
        {"initial",Json(v.initial)},{"sending",Json(j.sending)},{"frames",Json(double(j.frames))},{"bookmarks",Json(marks)}}).serialize();
    if(data.size()>240000)return false;
    DATA_BLOB plain={(DWORD)data.size(),(BYTE*)data.data()},encrypted{};
    if(!CryptProtectData(&plain,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&encrypted))return false;
    auto status=RegSetKeyValueW(HKEY_CURRENT_USER,links,v.identity.c_str(),REG_BINARY,encrypted.pbData,encrypted.cbData);
    LocalFree(encrypted.pbData);
    return status==ERROR_SUCCESS;
}
static bool load(const wstring &identity,Link &v){
    if(identity.empty())return false;
    DWORD size=0;
    if(RegGetValueW(HKEY_CURRENT_USER,links,identity.c_str(),RRF_RT_REG_BINARY,nullptr,nullptr,&size) || !size || size>262144)return false;
    std::vector<BYTE> bytes(size);
    if(RegGetValueW(HKEY_CURRENT_USER,links,identity.c_str(),RRF_RT_REG_BINARY,nullptr,bytes.data(),&size))return false;
    DATA_BLOB sealed={size,bytes.data()},plain{};
    if(!CryptUnprotectData(&sealed,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain))return false;
    string text((char*)plain.pbData,plain.cbData);LocalFree(plain.pbData);
    Json data;
    if(!forge_lookup::bounded_json(text,data) || num(data,"v")!=1 || wide(str(data,"identity"))!=identity)return false;
    auto sizeOnDisk=num(data,"size"),duration=num(data,"duration"),mtime=num(data,"modified"),frames=num(data,"frames");
    if(sizeOnDisk<=0 || sizeOnDisk>17179869184.0 || duration<1000 || duration>604800000 ||
       mtime<=0 || mtime>9e15 || frames<0 || frames>9e15)return false;
    v.path=wide(str(data,"path"));v.identity=identity;
    v.accountId=wide(str(data,"account"));v.user=str(data,"user");
    v.ed={str(data,"item"),str(data,"ino"),str(data,"ext"),str(data,"asin"),(uint64_t)sizeOnDisk,(uint64_t)mtime,(unsigned)duration};
    if(v.path.empty() || v.path.size()>=MAX_PATH || v.accountId.size()!=44 || !identifier(v.user) || !identifier(v.ed.item) ||
       !identifier(v.ed.ino) || (v.ed.extension!=".m4b" && v.ed.extension!=".m4a" && v.ed.extension!="hls") ||
       (v.ed.extension=="hls")!=(identity.compare(0,4,L"hls-")==0))return false;
    for(auto key:{"initial","dirty","sending"})if(!field(data,key).is<bool>())return false;
    v.initial=field(data,"initial").get<bool>();auto &j=v.journal;
    j.dirty=field(data,"dirty").get<bool>();j.sending=field(data,"sending").get<bool>();j.frames=(uint64_t)frames;
    return unpack(field(data,"pc"),j.local,v.ed.duration) && unpack(field(data,"base"),j.base,v.ed.duration) &&
           bookmarks(data,v.ed,v.baseline);
}
static bool findLink(const Api &api,const string &item,Link &result){
    HKEY key;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,links,0,KEY_QUERY_VALUE,&key))return false;
    bool found=false;
    for(DWORD i=0;i<4096;i++){
        WCHAR name[80];DWORD length=80;
        if(RegEnumValueW(key,i,name,&length,nullptr,nullptr,nullptr,nullptr))break;
        Link v;
        if(load(name,v) && v.ed.extension!="hls" && v.accountId==api.a.id && v.user==api.user && v.ed.item==item){
            result=std::move(v);found=true;break;
        }
    }
    RegCloseKey(key);return found;
}
// Messages are local constants. Never display server response bodies, URLs or tokens.
static const WCHAR blockedPath[]=L"ChickenShield requires an ordinary local file. Copy cloud placeholders or linked files to a local folder first.";
struct File {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    const WCHAR *inspect(const wstring &path,const Edition &ed,wstring &identity){
        if(!shield_plain_local(path.c_str()))return blockedPath;
        h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                      FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        WCHAR id[80];BY_HANDLE_FILE_INFORMATION info{};
        if(h==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(h,&info))
            return L"Cannot read the local file. Check that it is available offline and not locked by another app.";
        if(!book_identity(&info,id))return blockedPath;
        uint64_t bytes=(uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
        if(bytes!=ed.size)return L"Different file sizes. Select the matching book and local file, or download a new copy. No audio was transferred for this comparison.";
        std::ifstream in(fs::path(path),std::ios::binary);
        auto index=book_index::parse(in,bytes);
        if(!index.duration)return L"Cannot read the local M4B/M4A duration. Check that the book plays locally.";
        if(!ed.fits(index.duration,bytes))return L"Local and server durations differ by more than 1.5 seconds. Check the edition or download a new copy.";
        identity=id;return nullptr;
    }
};
static bool existing(const Link &v){
    File file;wstring id;
    return !file.inspect(v.path,v.ed,id) && id==v.identity;
}
// Verify editions by comparing the entire source, not a title or a similar
// running time. No local bytes ever leave this machine. Only create NEW files.
struct Transfer {
    wstring created;
    HANDLE output=INVALID_HANDLE_VALUE;
    ~Transfer(){
        if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);
        if(!created.empty())DeleteFileW(created.c_str());
    }
    const WCHAR *run(Api &api,Link &link,bool download,std::atomic<int> &percent){
        auto &ed=link.ed;
        auto &path=link.path;
        if(download && fs::path(path).extension().empty())path+=wide(ed.extension);
        if(path.size()>=MAX_PATH || !shield_plain_local(path.c_str()))return blockedPath;
        if(_wcsicmp(fs::path(path).extension().c_str(),wide(ed.extension).c_str()))
            return ed.extension==".m4b"?L"The selected server book requires a .m4b file.":L"The selected server book requires a .m4a file.";
        File input;
        if(!download){
            if(auto failure=input.inspect(path,ed,link.identity))return failure;
        }else{
            output=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(output==INVALID_HANDLE_VALUE){
                DWORD code=GetLastError();
                if(code==ERROR_FILE_EXISTS || code==ERROR_ALREADY_EXISTS)return L"That file already exists. Choose a new name. Existing files are never replaced.";
                return L"Cannot create the download. Choose a writable local folder and check free space.";
            }
            created=path;
        }
        Request r;
        if(!api.open(r,L"GET","/api/items/"+ed.item+"/file/"+ed.ino+"/download",nullptr)){
            if(api.status==403)return L"HTTP 403 on download. Check the user's Audiobookshelf download permission and proxy access. Linking also requires a download.";
            if(api.status==404)return L"HTTP 404 on download. The server could not find this audio file. Refresh the book list and check the server library.";
            if(api.status>=300 && api.status<400)return L"Download redirect blocked. Use the final HTTPS server address.";
            return api.error;
        }
        if(r.status!=200)return L"Expected a full audio download. The server returned a partial or empty response.";
        if(r.length>=0 && (uint64_t)r.length!=ed.size)return L"Download size differs from server metadata. Check the server library and reverse proxy.";
        std::vector<BYTE> remote(65536),local(65536);
        uint64_t total=0;ULONGLONG check=0;
        for(;;){
            DWORD n=0,used=0;
            if(api.policy.cancelled || !r.read(remote.data(),(DWORD)remote.size(),&n))return L"Transfer interrupted. Check the connection and retry.";
            if(total+n>ed.size)return L"Server sent more data than the listed file size. Refresh the server library.";
            if(!n)break;
            if(GetTickCount64()>=check){
                if(!api.allowed())return L"Transfer stopped. Check Egg Vault and retry.";
                check=GetTickCount64()+3000;
            }
            if(download){
                if(!WriteFile(output,remote.data(),n,&used,nullptr) || used!=n)return L"Cannot write the download. Check available disk space.";
            }else{
                if(!ReadFile(input.h,local.data(),n,&used,nullptr) || used!=n)return L"Local read failed during verification. Check the drive and retry.";
                if(memcmp(local.data(),remote.data(),n))return L"File contents differ despite matching size and duration. Even changed tags can cause this. Download a new copy to keep both.";
            }
            total+=n;percent=int(total*100/ed.size);
        }
        if(total!=ed.size)return L"Incomplete download. The transfer ended before the expected file size.";
        if(download){
            CloseHandle(output);output=INVALID_HANDLE_VALUE;
            if(auto failure=input.inspect(path,ed,link.identity))return failure;
        }
        Link prior;
        if(load(link.identity,prior))return L"This file is already linked to another item or account. Choose a different local copy.";
        Edition confirmed;
        if(!api.describe(ed.item,confirmed))return api.error;
        if(!confirmed.same(ed))return L"Server edition changed during verification. Refresh the book list and try again.";
        DWORD at=book_load_position(link.identity.c_str());
        if(at && at*1000ULL<ed.duration){
            link.journal.local.ms=at*1000;link.journal.dirty=true;
        }
        if(!persist(link))return L"Cannot save the protected link in this Windows profile.";
        created.clear();return nullptr;
    }
};
}
