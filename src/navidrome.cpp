// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <commctrl.h>
#include <filesystem>
#include <map>
#include "nav_catalog.h"
#include "mix_match.h"
#include "forge_encoder.h"
#include "shield_storage.h"
#include "shield_picker.h"
#include "../third_party/picojson/picojson.h"
#include "album_tags.h"
#include "app_theme.h"
#include "track_caption.h"
#include <winhttp.h>
#include <wincrypt.h>
#include <shlwapi.h>
#include <xmllite.h>
#include <atomic>
#include <wincred.h>
#include "nav_ref.h"
#include "bawk_tags.h"
#include "mp3_path.h"
#include "nav_quality.h"
#include "folder_hints.h"
#include <mutex>
#include <memory>
#include <string>
#include <vector>
using std::wstring;
using std::string;
static std::mutex quality_lock;
struct TrackHint {NavQuality audio;wstring folder;};
static std::map<std::pair<wstring,string>,TrackHint> hints;
static std::map<std::pair<wstring,string>,NavQuality> probed;
static std::map<std::pair<wstring,string>,string> track_albums;
#include "vault_accounts.h"
struct Query{
    bool vaulted=false,requestedAudio=false,gatewayFailed=false;
    wstring url,user,password,status,key;
    string album_id,song_id,cover_id;
    bool mix_metadata=false;
    std::vector<wstring> mix_titles,mix_artists;
    std::vector<unsigned> durations;
    std::vector<wstring> songs;
    std::vector<bawk_fm::Tags> presenter;
    std::vector<NavQuality> qualities;
    std::vector<NavAlbum> albums;
    std::set<string> ids;
    unsigned offset=0,rows=0,song_seconds=0;uint64_t song_bytes=0;
    bool describe=false;wstring artist_name,album_name,song_name;
    bool sync=false,ok=false,ampache=false;
    std::atomic<bool> cancelled{false};
    std::atomic<bool> done{false};
    ~Query(){SecureZeroMemory(password.data(),password.size()*sizeof(wchar_t));}
};
static string utf8(const wstring &w){
    int n=WideCharToMultiByte(CP_UTF8,0,w.data(),w.size(),nullptr,0,nullptr,nullptr);
    string s(n,0);WideCharToMultiByte(CP_UTF8,0,w.data(),w.size(),s.data(),n,nullptr,nullptr);return s;
}
static string hex(const BYTE*,size_t);
static bool store_login(const Query &q,const wstring &key){
    if(EggVault(EGG_STATE,nullptr)!=EGG_NONE)
        return vault_store(music_account(key,q.ampache,q.user,q.url),q.password);
    wstring target=L"MANTRA/Navidrome/"+key;
    CREDENTIALW c{};c.Type=CRED_TYPE_GENERIC;c.TargetName=target.data();c.UserName=(LPWSTR)q.user.c_str();
    c.Comment=(LPWSTR)q.url.c_str();c.CredentialBlob=(BYTE*)q.password.data();c.CredentialBlobSize=q.password.size()*sizeof(wchar_t);
    c.Persist=CRED_PERSIST_LOCAL_MACHINE;return CredWriteW(&c,0);
}
static bool load_login(Query &q){
    if(!nav_key(q.key))return false;
    MusicAccount account;
    bool mounted=service_account(q.key,account);
    if(EggVault(EGG_STATE,nullptr)!=EGG_NONE){
        if(!mounted)return false;
        EggRequest req={};if(!account.fill(req))return false;
        int result=EggVault(EGG_CHECK_SERVER,&req);
        if(result<0){q.status=L"Unlock Egg Vault under Sources to use this account.";return false;}
        if(result==1){
            q.url=account.url;q.user=account.user;q.ampache=account.service==EGG_AMP;q.vaulted=true;
            return true;
        }
    }
    PCREDENTIALW c=nullptr;
    if(!CredReadW((L"MANTRA/Navidrome/"+q.key).c_str(),CRED_TYPE_GENERIC,0,&c))return false;
    q.url=c->Comment?c->Comment:L"";q.user=c->UserName?c->UserName:L"";
    bool ok=c->CredentialBlob && c->CredentialBlobSize && c->CredentialBlobSize%sizeof(wchar_t)==0 &&
        (!mounted || same_login(q.url,q.user,account.url,account.user));
    if(ok)q.password.assign((wchar_t*)c->CredentialBlob,c->CredentialBlobSize/sizeof(wchar_t));
    if(c->CredentialBlob)SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);
    CredFree(c);return ok;
}
#include "nav_tree.inc"
static string hex(const BYTE *p,size_t n){
    const char digits[]="0123456789abcdef";string s;
    for(size_t i=0;i<n;i++){s+=digits[p[i]>>4];s+=digits[p[i]&15];}return s;
}
static string encoded(const string &input){
    string s;for(unsigned char b:input){s+='%';s+=hex(&b,1);}return s;
}
static bool auth(Query &q,string &body){
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return false;
    BYTE random[16],digest[16];DWORD size=sizeof(digest);bool ok=false;
    if(CryptGenRandom(provider,sizeof(random),random) && CryptCreateHash(provider,CALG_MD5,0,0,&hash)){
        string salt=hex(random,sizeof(random)), pass=utf8(q.password);
        ok=CryptHashData(hash,(BYTE*)pass.data(),pass.size(),0) && CryptHashData(hash,(BYTE*)salt.data(),salt.size(),0)
            && CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0);
        SecureZeroMemory(pass.data(),pass.size());
        if(ok)body="v=1.16.1&c=MANTRA&u="+encoded(utf8(q.user))+"&s="+salt+"&t="+hex(digest,size);
    }
    if(hash)CryptDestroyHash(hash);CryptReleaseContext(provider,0);return ok;
}
static wstring attribute(IXmlReader *r,const wchar_t *key){
    const wchar_t *v=nullptr;wstring text;
    if(r->MoveToAttributeByName(key,nullptr)==S_OK){if(r->GetValue(&v,nullptr)==S_OK)text=v;r->MoveToElement();}
    return text;
}
static bool parse(Query &q,const std::vector<BYTE> &bytes){
    IStream *stream=SHCreateMemStream(bytes.data(),bytes.size());IXmlReader *r=nullptr;
    if(!stream)return false;
    HRESULT hr=CreateXmlReader(__uuidof(IXmlReader),(void**)&r,nullptr);bool root=false,list=false;
    if(SUCCEEDED(hr)){
        r->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit);
        hr=r->SetInput(stream);XmlNodeType type;
        while(SUCCEEDED(hr) && (hr=r->Read(&type))==S_OK){
            if(type!=XmlNodeType_Element)continue;
            const wchar_t *name=nullptr;r->GetLocalName(&name,nullptr);
            if(!name)continue;
            if(!wcscmp(name,L"subsonic-response"))root=attribute(r,L"status")==L"ok";
            else if(root && q.describe && !wcscmp(name,L"song") && utf8(attribute(r,L"id"))==q.song_id){
                auto album=attribute(r,L"albumId");
                auto path=attribute(r,L"path");
                auto summary=folder_hints::server_summary(path);
                if(!album.empty() || !path.empty()){
                    std::lock_guard<std::mutex> guard(quality_lock);
                    if(!album.empty())track_albums[{q.key,q.song_id}]=utf8(album);
                    if(!path.empty())hints[{q.key,q.song_id}].folder=std::move(summary);
                }
                list=true;q.artist_name=attribute(r,L"artist");q.album_name=attribute(r,L"album");q.song_name=attribute(r,L"title");
                q.song_seconds=wcstoul(attribute(r,L"duration").c_str(),nullptr,10);q.song_bytes=wcstoull(attribute(r,L"size").c_str(),nullptr,10);
            }
            else if(root && !q.album_id.empty() && !wcscmp(name,L"album") && utf8(attribute(r,L"id"))==q.album_id){list=true;q.cover_id=utf8(attribute(r,L"coverArt"));}
            else if(list && !q.album_id.empty() && !wcscmp(name,L"song")){
                auto suffix=attribute(r,L"suffix"),mime=attribute(r,L"contentType"),title=attribute(r,L"title");
                bool mp3=!_wcsicmp(suffix.c_str(),L"mp3") || !_wcsicmp(mime.c_str(),L"audio/mpeg");
                if(!mp3 && _wcsicmp(suffix.c_str(),L"flac") && _wcsicmp(mime.c_str(),L"audio/flac") && _wcsicmp(mime.c_str(),L"audio/x-flac"))continue;
                auto id=utf8(attribute(r,L"id"));if(id.empty() || id.size()>2048)continue;
                NavQuality meta{};
                auto numeric=[&](const wchar_t *name,unsigned limit){
                    auto value=attribute(r,name);wchar_t *end=nullptr;auto n=wcstoul(value.c_str(),&end,10);
                    return *end || n>limit?0u:(unsigned)n;
                };
                meta.kbps=numeric(L"bitRate",65535);meta.bits=numeric(L"bitDepth",32);meta.rate=numeric(L"samplingRate",1048575);
                auto path=attribute(r,L"path");auto slash=path.find_last_of(L"/\\");
                if(slash!=wstring::npos)meta.medium=medium_words(path.substr(0,slash).c_str());
                if(q.mix_metadata){q.mix_titles.push_back(title);q.mix_artists.push_back(attribute(r,L"artist"));q.durations.push_back(numeric(L"duration",86400));}
                q.qualities.push_back(meta);
                auto summary=folder_hints::server_summary(path);
                {
                    std::lock_guard<std::mutex> lock(quality_lock);
                    auto &hint=hints[{q.key,id}];
                    hint.audio=meta;
                    if(!path.empty())hint.folder=std::move(summary);
                    track_albums[{q.key,id}]=q.album_id;
                }
                q.presenter.push_back(bawk_fm::tags(attribute(r,L"artist"),title,attribute(r,L"album")));
                for(auto &c:title)if(c<32 || c==L'\\' || c==L'/')c=L' ';
                auto encoded_id=hex((BYTE*)id.data(),id.size());
                wchar_t num[24];swprintf(num,24,L"%02u · ",(unsigned)q.songs.size()+1);
                q.songs.push_back(L"nav://"+q.key+L"/"+wide(encoded_id)+L"\\"+num+title.substr(0,512)+(mp3?L".mp3":L".flac"));
            }
            else if(root && !wcscmp(name,L"albumList2"))list=true;
            else if(list && !wcscmp(name,L"album")){
                auto title=attribute(r,L"name"),artist=attribute(r,L"artist");
                auto id=utf8(attribute(r,L"id"));++q.rows;
                if(!id.empty() && q.ids.insert(id).second){
                    auto date=attribute(r,L"year");
                    int year=date.size()==4 && date.find_first_not_of(L"0123456789")==date.npos?_wtoi(date.c_str()):0;
                    q.albums.push_back({id,utf8(artist.empty()?title:artist+L" — "+title),utf8(attribute(r,L"genre")),utf8(artist),year});
                }
            }else if(!wcscmp(name,L"error"))q.status=L"Server rejected the request. Check your login and Subsonic API access.";
        }
        r->Release();
    }
    stream->Release();return hr==S_FALSE && root && list;
}
#include "https_request.h"
// Packaged integration check through the same GET/POST and response reader
// used by discovery and streaming. It accepts no credentials or arbitrary URL.
extern "C" int verify_tunnel_https(const wchar_t *host,BOOL gateway){
    MetadataPolicy mode;
    if(!mode.capture() || mode.route!=(gateway?ROUTE_CLUCKIFY:ROUTE_ADAPTER))return 1;
    for(bool post:{false,true}){
        Request r;std::string form="fixture=1";
        if(!r.open(host,8443,L"/test",post?&form:nullptr,&mode) ||
           (gateway?!r.proxy:!r.protected_handle) || r.status!=200)return 1;
        std::string data;char buf[32];DWORD got=0;
        do{
            if(!r.read(buf,sizeof(buf),&got) || data.size()+got>32)return 1;
            data.append(buf,got);
        }while(got);
        if(data!=(post?"MANTRA:POST":"MANTRA:GET"))return 1;
    }
    return 0;
}
static bool open_request(Query &q,Request &r){
    URL_COMPONENTS u{};u.dwStructSize=sizeof(u);u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=u.dwUserNameLength=u.dwPasswordLength=(DWORD)-1;
    if(!WinHttpCrackUrl(q.url.c_str(),0,0,&u) || u.nScheme!=INTERNET_SCHEME_HTTPS || !u.dwHostNameLength || u.dwExtraInfoLength || u.dwUserNameLength || u.dwPasswordLength){
        q.status=L"Enter an HTTPS base URL with no username, query or fragment.";return false;
    }
    wstring host(u.lpszHostName,u.dwHostNameLength),path;
    if(u.dwUrlPathLength)path.assign(u.lpszUrlPath,u.dwUrlPathLength);
    while(!path.empty() && path.back()==L'/')path.pop_back();
    path+=q.describe?L"/rest/getSong.view":!q.cover_id.empty()?L"/rest/getCoverArt.view":q.song_id.empty()?(q.album_id.empty()?L"/rest/getAlbumList2.view":L"/rest/getAlbum.view"):L"/rest/stream.view";
    string body;q.status=L"Could not prepare the secure request.";
    MusicAccount binding;
    if(q.vaulted){
        if(!service_account(q.key,binding) || binding.url!=q.url || binding.user!=q.user ||
           binding.service!=(q.ampache?EGG_AMP:EGG_NAV))return false;
        SecureZeroMemory(q.password.data(),q.password.size()*sizeof(wchar_t));q.password.clear();
        if(vault_login(binding,q.password)!=1){q.status=L"Unlock Egg Vault to reconnect.";return false;}
    }
    bool ready=auth(q,body);
    if(q.vaulted){SecureZeroMemory(q.password.data(),q.password.size()*sizeof(wchar_t));q.password.clear();}
    if(!ready)return false;
    if(q.describe)body+="&id="+encoded(q.song_id);
    else if(!q.cover_id.empty())body+="&size=256&id="+encoded(q.cover_id);
    else if(!q.song_id.empty())body+="&format=raw&id="+encoded(q.song_id);
    else if(!q.album_id.empty())body+="&id="+encoded(q.album_id);
    else body+="&type="+string(q.sync?"alphabeticalByName&size=200":"newest&size=50")+"&offset="+std::to_string(q.offset);
    bool opened=r.open(host.c_str(),u.nPort,path.c_str(),&body);
    SecureZeroMemory(body.data(),body.size());
    if(!opened){q.status=r.failure();return false;}
    auto code=r.status;
    if(code!=200){
        q.status=L"Server returned HTTP "+std::to_wstring(code)+L". Check the server base URL.";return false;
    }
    return true;
}
static void fetch(Query &q){
    Request r;if(!open_request(q,r))return;
    std::vector<BYTE> bytes;BYTE chunk[8192];DWORD n;
    q.status=L"Could not read the album list.";
    do{if(!r.read(chunk,sizeof(chunk),&n) || bytes.size()+n>1024*1024)return;
       bytes.insert(bytes.end(),chunk,chunk+n);}while(n);
    q.ok=parse(q,bytes);
    if(q.ok && q.vaulted)vault_used(music_account(q.key,q.ampache,q.user,q.url));
}
HBITMAP cover_bytes(const BYTE*,unsigned);
extern "C" HBITMAP nav_cover(const wchar_t *key,const char *id){
    HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    Query q;q.key=key;q.album_id=id;
    if(load_login(q))fetch(q);
    HBITMAP image=nullptr;Request r;
    if(q.ok && !q.cover_id.empty() && open_request(q,r)){
        std::vector<BYTE> bytes;BYTE piece[8192];DWORD got=0;
        while(r.read(piece,sizeof(piece),&got)){
            if(!got){if(!bytes.empty())image=cover_bytes(bytes.data(),(unsigned)bytes.size());break;}
            if(bytes.size()+got>2*1024*1024)break;
            bytes.insert(bytes.end(),piece,piece+got);
        }
    }
    if(SUCCEEDED(com))CoUninitialize();return image;
}
static DWORD WINAPI worker(void *arg){
    std::unique_ptr<std::shared_ptr<Query>> owner((std::shared_ptr<Query>*)arg);
    auto &q=**owner;HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    do{
        q.rows=0;q.ok=false;auto before=q.albums.size();fetch(q);
        if(!q.ok || !q.sync || q.rows<200)break;
        if(before==q.albums.size() || q.offset>=1000000){q.ok=false;q.status=L"Server pagination did not complete.";break;}
        q.offset+=q.rows;
    }while(!q.cancelled);
    if(q.ok)q.status=L"Albums: "+std::to_wstring(q.albums.size());
    if(!q.sync)SecureZeroMemory(q.password.data(),q.password.size()*sizeof(wchar_t));
    q.done=true;
    if(SUCCEEDED(hr))CoUninitialize();return 0;
}
extern "C" bool nav_quality(const wchar_t *path,unsigned *bits,unsigned *rate,int *medium){
    NavRef ref;if(mp3_path(path) || !nav_ref(path,ref))return false;
    auto key=std::make_pair(ref.key,ref.id);NavQuality meta;
    {std::lock_guard<std::mutex> lock(quality_lock);
     auto it=hints.find(key);if(it!=hints.end())meta=it->second.audio;
     auto saved=probed.find(key);if(saved!=probed.end()){
         *bits=saved->second.bits;*rate=saved->second.rate;*medium=saved->second.medium;return true;
     }}
    Query q;q.key=ref.key;q.song_id=ref.id;Request req;
    if(load_login(q) && open_request(q,req)){
        auto read=[&](unsigned char *dst,size_t len){
            while(len){DWORD n=0;if(!req.read(dst,(DWORD)len,&n) || !n)return false;dst+=n;len-=n;}
            return true;
        };
        string tag;NavQuality real=meta;
        if(probe_flac(read,real,tag)){
            if(!tag.empty())real.medium=medium_words(wide(tag).c_str());
            meta=real;std::lock_guard<std::mutex> lock(quality_lock);probed[key]=meta;
        }
    }
    *bits=meta.bits;*rate=meta.rate;*medium=meta.medium;return meta.bits && meta.rate;
}
#include "cache_settings.inc"
#include "nav_tracks.inc"
static wstring input(HWND h,int id){
    HWND edit=GetDlgItem(h,id);wstring s(GetWindowTextLengthW(edit)+1,0);
    s.resize(GetWindowTextW(edit,s.data(),s.size()));return s;
}
static INT_PTR CALLBACK dialog(HWND h,UINT m,WPARAM w,LPARAM parameter){
    auto state=(std::shared_ptr<Query>*)GetWindowLongPtrW(h,DWLP_USER);
    if(m==WM_INITDIALOG){theme_dialog(h);SetWindowLongPtrW(h,DWLP_USER,(LONG_PTR)new std::shared_ptr<Query>());
        bool ampache=parameter!=0;
        if(ampache){
            SetPropW(h,L"MantraAmpache",(HANDLE)1);
            SetWindowTextW(h,L"Ampache - HTTPS");
            SetDlgItemTextW(h,2110,L"API key");
            SetDlgItemTextW(h,2105,L"Use your Ampache API key or dedicated Subsonic password. Enter the server base URL.");
        }
        auto root=TreeView_GetSelection(library_tree);
        while(root && TreeView_GetParent(library_tree,root))root=TreeView_GetParent(library_tree,root);
        auto it=sources.find(root);
        if(it==sources.end() || it->second.catalog.ampache!=ampache){
            wchar_t last[40]={};DWORD bytes=sizeof(last);
            RegGetValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\Phase1",ampache?L"LastAmpacheSource":L"LastNavSource",RRF_RT_REG_SZ,nullptr,last,&bytes);
            it=std::find_if(sources.begin(),sources.end(),[&](auto &s){return s.second.catalog.ampache==ampache && s.second.file.stem().wstring()==last;});
            if(it==sources.end())it=std::find_if(sources.begin(),sources.end(),[&](auto &s){return s.second.catalog.ampache==ampache;});
        }
        if(it==sources.end())SetDlgItemTextW(h,2101,L"https://");
        else{
            SetDlgItemTextW(h,2101,wide(it->second.catalog.url).c_str());SetDlgItemTextW(h,2102,wide(it->second.catalog.user).c_str());
            SetDlgItemTextW(h,2105,L"Leave the secret blank to reuse the saved login.");
        }
        return TRUE;}
    if(m==WM_CLOSE || (m==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,0);return TRUE;}
    if(m==WM_DESTROY){KillTimer(h,1);if(state && *state)(*state)->cancelled=true;delete state;return TRUE;}
    if(m==WM_COMMAND && (LOWORD(w)==2104 || LOWORD(w)==2107) && state && !*state){
        auto q=std::make_shared<Query>();q->ampache=GetPropW(h,L"MantraAmpache")!=nullptr;q->sync=LOWORD(w)==2107;q->url=input(h,2101);q->user=input(h,2102);q->password=input(h,2103);
        SetDlgItemTextW(h,2103,L"");
        if(q->sync && EggVault(EGG_STATE,nullptr)==EGG_LOCKED){
            SetDlgItemTextW(h,2105,L"Unlock Egg Vault under Sources before saving.");return TRUE;
        }
        if(q->password.empty())for(auto &[handle,source]:sources){
            if(source.catalog.ampache!=q->ampache || !same_login(q->url,q->user,wide(source.catalog.url),wide(source.catalog.user)))continue;
            Query saved;saved.key=source.file.stem().wstring();
            if(load_login(saved) && same_login(q->url,q->user,saved.url,saved.user)){
                q->password.swap(saved.password);q->vaulted=saved.vaulted;
                if(q->vaulted){q->key=saved.key;q->url=saved.url;}
            }
            break;
        }
        if(q->user.empty() || (!q->vaulted && q->password.empty())){SetDlgItemTextW(h,2105,q->ampache?L"Enter your Ampache username and API key or Subsonic password.":L"Enter your username and password.");return TRUE;}
        auto arg=new std::shared_ptr<Query>(q);
        HANDLE t=CreateThread(nullptr,0,worker,arg,0,nullptr);
        if(!t){delete arg;SetDlgItemTextW(h,2105,L"Could not start the request.");return TRUE;}
        CloseHandle(t);*state=q;SendDlgItemMessageW(h,2106,LB_RESETCONTENT,0,0);
        EnableWindow(GetDlgItem(h,2107),FALSE);EnableWindow(GetDlgItem(h,2104),FALSE);SetDlgItemTextW(h,2105,L"Connecting…");SetTimer(h,1,100,nullptr);return TRUE;
    }
    if(m==WM_TIMER && state && *state && (*state)->done){
        KillTimer(h,1);auto &q=**state;
        if(q.ok && q.sync)q.status=save_source(q)?L"Added to Music folders. Albums: "+std::to_wstring(q.albums.size()):L"Could not save library.";
        if(q.ok)for(size_t i=0;i<std::min<size_t>(50,q.albums.size());++i)
            SendDlgItemMessageW(h,2106,LB_ADDSTRING,0,(LPARAM)wide(q.albums[i].title).c_str());
        EnableWindow(GetDlgItem(h,2107),TRUE);
        SetDlgItemTextW(h,2105,(*state)->status.c_str());EnableWindow(GetDlgItem(h,2104),TRUE);state->reset();return TRUE;
    }
    return FALSE;
}
extern "C" void server_dialog(HWND owner,int ampache){DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2100),owner,dialog,ampache);}

extern "C" int nav_skin_album(const wchar_t *track,wchar_t *out,size_t capacity){
    NavRef ref;if(!nav_ref(track,ref))return 0;
    std::lock_guard<std::mutex> guard(quality_lock);
    auto it=track_albums.find({ref.key,ref.id});if(it==track_albums.end())return 0;
    auto key=ref.key+L"/"+wide(it->second);
    if(key.size()>=capacity)return 0;
    wcscpy(out,key.c_str());return 1;
}

extern "C" bool now_remote_album(const wchar_t *track,bool reveal){
    NavRef ref;if(!nav_ref(track,ref))return false;
    string id;
    {
        std::lock_guard<std::mutex> guard(quality_lock);
        auto it=track_albums.find({ref.key,ref.id});
        if(it==track_albums.end())return false;
        id=it->second;
    }
    for(const auto &[root,source]:sources){
        if(source.file.stem().wstring()!=ref.key)continue;
        for(const auto &album:source.catalog.albums)if(album.id==id){
            return !reveal || rabbit_reveal_remote(ref.key.c_str(),id.c_str());
        }
    }
    return false;
}
extern "C" HBITMAP nav_track_cover(const wchar_t *track){
    NavRef ref;if(!nav_ref(track,ref))return nullptr;
    string album;
    {
        std::lock_guard<std::mutex> guard(quality_lock);
        auto it=track_albums.find({ref.key,ref.id});
        if(it==track_albums.end())return nullptr;
        album=it->second;
    }
    return nav_cover(ref.key.c_str(),album.c_str());
}

extern "C" void nav_describe_track(const wchar_t *path,wchar_t *artist,wchar_t *album,wchar_t *title){
    NavRef ref;if(!nav_ref(path,ref))return;
    Query q;q.key=ref.key;q.song_id=ref.id;q.describe=true;
    if(load_login(q))fetch(q);
    if(q.ok){
        wcsncpy(artist,q.artist_name.c_str(),511);
        wcsncpy(album,q.album_name.c_str(),511);
        wcsncpy(title,q.song_name.c_str(),511);
    }
}

#include "metadata_cover.h"
#include "rabbit.inc"
#include "metadata_info.inc"
extern "C" void forge_playlist(HWND owner,int count,const wchar_t* (*path)(int)){
    if(!count){MessageBoxW(owner,L"Add tracks to the playlist first.",L"Album Forge",MB_OK);return;}
    std::vector<MixTrack> tracks;
    for(int i=0;i<count;i++){auto p=path(i);if(!p)return;MixTrack t;t.path=p;t.mp3=mp3_path(p);tracks.push_back(std::move(t));}
    rabbit::mix_export::open(std::move(tracks));
}
extern "C" int forge_key(MSG *msg){auto h=rabbit::mix_export::window;return h && IsDialogMessageW(h,msg);}
extern "C" void forge_close(){if(auto h=rabbit::mix_export::window)DestroyWindow(h);}

#include "vault_ui.inc"

#include "scene_import.inc"
#include "shield_local_picker.inc"
#include "scene_export.inc"
#include "shelf_api.inc"
#include "shelf_store.inc"
#include "shelf_dialog.inc"
#include "shelf_worker.inc"
#include "book_decode.inc"
