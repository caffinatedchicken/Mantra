// SPDX-License-Identifier: GPL-3.0-or-later
// Included once beside the existing HTTPS, Egg Vault and book adapters.
#include "shelf_hls.h"
#include "book_store.h"
#include "book_index.h"
#include "book.h"
namespace shelf {
using std::wstring;
namespace fs=std::filesystem;
static wstring guid(){
    GUID g{};WCHAR buf[40];
    if(FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g,buf,40))return {};
    return buf;
}
static bool account(MusicAccount &a,const wstring &id={}){
    EggRequest q{};
    for(int i=0;i<512;i++){
        q.index=i;
        if(EggVault(EGG_ROW,&q)!=1)break;
        if(q.service==EGG_SHELF && (id.empty() || q.id==id)){
            a={EGG_SHELF,q.id,q.account,q.destination};return true;
        }
    }
    return false;
}
static void wipe(string &s){SecureZeroMemory(s.data(),s.size());s.clear();}
static void wipe_json(Json &v){
    if(v.is<string>())wipe(v.get<string>());
    else if(v.is<Object>())for(auto &entry:v.get<Object>())wipe_json(entry.second);
    else if(v.is<picojson::array>())for(auto &entry:v.get<picojson::array>())wipe_json(entry);
}
struct Sensitive {
    string body,response;
    Json doc;
    ~Sensitive(){wipe(body);wipe(response);wipe_json(doc);}
};
struct Api {
    MusicAccount a{};
    string user;
    wstring host,prefix;
    INTERNET_PORT port=0;
    MetadataPolicy policy;
    VaultBuffer token;
    bool authenticated=false,denied=false;
    HANDLE stop=nullptr;
    ULONGLONG deadline=0;
    bool cancelled(){
        if(stop && !deadline && WaitForSingleObject(stop,0)==WAIT_OBJECT_0)deadline=GetTickCount64()+4500;
        return policy.cancelled || (deadline && GetTickCount64()>=deadline);
    }
    const WCHAR *error=L"Audiobookshelf is offline or blocked.";
    DWORD status=0;
    bool setup(const MusicAccount &acc){
        a=acc;
        if(a.service!=EGG_SHELF || !endpoint(utf8(a.url)) || !token.q)return false;
        URL_COMPONENTS u{};u.dwStructSize=sizeof(u);
        u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=u.dwUserNameLength=u.dwPasswordLength=(DWORD)-1;
        if(!WinHttpCrackUrl(a.url.c_str(),0,0,&u) || u.nScheme!=INTERNET_SCHEME_HTTPS || !u.dwHostNameLength ||
           u.dwUserNameLength || u.dwPasswordLength || u.dwExtraInfoLength || !u.nPort)return false;
        host.assign(u.lpszHostName,u.dwHostNameLength);port=u.nPort;
        prefix=u.dwUrlPathLength?wstring(u.lpszUrlPath,u.dwUrlPathLength):L"";
        return policy.capture() && a.fill(*token.q);
    }
    bool allowed(){
        return token.q && !policy.cancelled && EggVault(EGG_CHECK_SHELF,token.q)==1;
    }
    void invalidate(){
        if(token.q)SecureZeroMemory(token.q->secret,sizeof(token.q->secret));
        authenticated=false;
    }
    bool open(Request &r,const WCHAR *verb,const string &path,string *body,bool login=false){
        status=0;
        if(cancelled())return false;
        if(!login && (!authenticated || !allowed())){invalidate();error=L"Unlock Egg Vault to sync.";return false;}
        if(login && (EggVault(EGG_STATE,nullptr)!=EGG_OPEN || path!="/login"))return false;
        if(path.empty() || path.front()!='/' || path.find("..")!=string::npos)return false;
        // The token is sealed in process memory between calls. Never use a server-supplied URL.
        auto secret=token.q->secret;
        DWORD bytes=sizeof(token.q->secret)-sizeof(token.q->secret)%CRYPTPROTECTMEMORY_BLOCK_SIZE;
        if(!login && !CryptUnprotectMemory(secret,bytes,CRYPTPROTECTMEMORY_SAME_PROCESS)){invalidate();return false;}
        ShelfHTTP http{verb,login?L"":secret};
        bool ok=r.open(host.c_str(),port,(prefix+wide(path)).c_str(),body,&policy,&http);
        if(!login && !CryptProtectMemory(secret,bytes,CRYPTPROTECTMEMORY_SAME_PROCESS)){invalidate();return false;}
        if(!ok){error=r.failure();return false;}
        status=r.status;
        if(status==401 || status==403){invalidate();error=L"Login or permission denied. Check your account and Egg Vault.";}
        else if(status<200 || status>=300)error=L"Request refused. Check the server address, access and file permissions.";
        return status>=200 && status<300;
    }
    bool exchange(const WCHAR *verb,const string &path,string *body,Json *doc,bool login=false){
        Request r;
        if(!open(r,verb,path,body,login))return false;
        if(!doc)return true;
        Sensitive reply;
        char buf[16384];DWORD got;
        for(;;){
            if(cancelled() || !r.read(buf,sizeof(buf),&got) || reply.response.size()+got>8*1024*1024)return false;
            if(!got)break;
            reply.response.append(buf,got);SecureZeroMemory(buf,got);
        }
        if(!forge_lookup::bounded_json(reply.response,*doc,8*1024*1024)){
            error=L"Invalid or oversized Audiobookshelf response.";return false;
        }
        return true;
    }
    bool login(EggRequest *fresh=nullptr){
        invalidate();
        VaultBuffer stored;
        if(!fresh){
            if(!stored.q || !a.fill(*stored.q) || EggVault(EGG_SHELF_LOGIN,stored.q)!=1){
                error=L"Unlock Egg Vault or check the saved Audiobookshelf login.";return false;
            }
            fresh=stored.q;
        }
        Sensitive data;
        wstring pass(fresh->secret);
        string raw=utf8(pass);
        SecureZeroMemory(pass.data(),pass.size()*sizeof(WCHAR));
        Json password(raw);wipe(raw);
        data.body="{\"username\":"+Json(utf8(a.user)).serialize()+",\"password\":";
        string quoted=password.serialize();wipe_json(password);data.body+=quoted;wipe(quoted);data.body+='}';
        if(!exchange(L"POST","/login",&data.body,&data.doc,true)){
            denied=status==401 || status==403 || status==429;
            return false;
        }
        denied=false;
        const auto &profile=field(data.doc,"user");
        string who=str(profile,"id");
        if(!identifier(who) || (!user.empty() && user!=who) || _wcsicmp(wide(str(profile,"username")).c_str(),a.user.c_str())){
            error=L"Server account changed. Verify the account before syncing.";return false;
        }
        string access=str(profile,"accessToken");
        if(access.empty())access=str(profile,"token");
        if(access.empty() || access.size()>2047 || access.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~+/=")!=string::npos){
            wipe(access);error=L"No valid Audiobookshelf access token.";return false;
        }
        for(size_t i=0;i<access.size();i++)token.q->secret[i]=(WCHAR)access[i];
        wipe(access);
        if(!CryptProtectMemory(token.q->secret,4096,CRYPTPROTECTMEMORY_SAME_PROCESS)){invalidate();return false;}
        user=who;authenticated=true;
        return true;
    }
    bool get(const string &path,Json &j){
        if(exchange(L"GET",path,nullptr,&j))return true;
        // A short-lived token may expire during a pause. Retry only safe reads,
        // once, before releasing the audio gate. Never replay a session POST.
        if(status!=401)return false;
        if(!login()){status=401;return false;}
        return exchange(L"GET",path,nullptr,&j);
    }
    bool send(const WCHAR *verb,const string &path,const Object &values,Json *reply=nullptr){
        auto body=Json(values).serialize();
        return exchange(verb,path,&body,reply);
    }
    bool describe(const string &id,Edition &ed,bool stream=false,Json *details=nullptr){
        Json value;
        if(!identifier(id) || !get("/api/items/"+id+"?expanded=1",value))return false;
        if(stream){
            string signature;
            if(!streamBook(value,id,ed,signature)){error=L"Cannot verify the audio tracks or duration on Audiobookshelf.";return false;}
            ed.ino=cache_hash(L"Storyteller tracks",signature);
            if(ed.ino.empty())return false;
            if(details)*details=std::move(value);
        }else if(!edition(value,id,ed)){
            auto &files=array(field(value,"media"),"audioFiles");
            error=files.empty()?L"No audio files reported for this book. Check the library scan.":
                  files.size()>1?L"Multiple audio files. Choose Stream and play instead of linking a single file.":
                  L"Cannot verify one M4B/M4A with valid duration and file metadata. Try Stream and play.";
            return false;
        }
        return true;
    }
    bool read(const Edition &ed,Progress &p){
        Json value;
        if(!get("/api/me/progress/"+ed.item,value)){
            if(status!=404)return false;
            p={};return true;
        }
        return progress(value,ed,p);
    }
    bool readMarks(const Edition &ed,Marks &marks){
        Sensitive data;
        if(!get("/api/me/bookmarks/"+ed.item,data.doc)){
            if(status!=404 || !get("/api/me",data.doc) || str(data.doc,"id")!=user)return false;
        }
        return bookmarks(data.doc,ed,marks);
    }
    bool changeMark(const Edition &ed,unsigned time,const string &title,bool edit){
        auto path="/api/me/item/"+ed.item+"/bookmark";
        if(title.empty())return exchange(L"DELETE",path+"/"+std::to_string(time),nullptr,nullptr);
        return send(edit?L"PATCH":L"POST",path,{{"time",Json(double(time))},{"title",Json(title)}});
    }
    bool media(const string &path,string &bytes,size_t limit){
        bytes.clear();
        for(int attempt=0;attempt<2;attempt++){
            Request r;
            if(open(r,L"GET",path,nullptr))return drainMedia(r,bytes,limit);
            if(attempt || status!=401 || !login())break;
        }
        return false;
    }
    bool drainMedia(Request &r,string &bytes,size_t limit){
        if(r.status!=200 || r.length>(long long)limit)return false;
        char buf[32768];DWORD n;
        for(;;){
            if((stop && WaitForSingleObject(stop,0)!=WAIT_TIMEOUT) || !r.read(buf,sizeof(buf),&n) || bytes.size()+n>limit)return false;
            if(!n)break;
            bytes.append(buf,n);
        }
        return !bytes.empty() && (r.length<0 || (uint64_t)r.length==bytes.size()) && allowed();
    }
    bool checkPlaylist(const string &id,unsigned duration){
        string body;
        return media("/hls/"+id+"/output.m3u8",body,8*1024*1024) && playlist(body,duration);
    }
    bool start(const Edition &ed,string &id){
        Json reply;
        Object device{{"deviceId",Json(utf8(a.id))},{"clientName",Json("MANTRA Storyteller")},{"model",Json("Windows")}};
        bool hls=ed.extension=="hls";
        if(!send(L"POST","/api/items/"+ed.item+"/play",{{"deviceInfo",Json(device)},{"forceDirectPlay",Json(!hls)},{"forceTranscode",Json(hls)},
            {"mediaPlayer",Json("MANTRA")}},&reply))return false;
        auto key=str(reply,"id");
        if(!identifier(key) || str(reply,"libraryItemId")!=ed.item)return false;
        if(hls){
            auto &tracks=array(reply,"audioTracks");
            string path="/hls/"+key+"/output.m3u8";
            if(tracks.size()!=1 || str(tracks[0],"contentUrl")!=path ||
               !checkPlaylist(key,ed.duration)){
                if(authenticated)send(L"POST","/api/session/"+key+"/close",{});
                return false;
            }
        }
        id=key;return true;
    }
    bool sync(const string &id,const Edition &ed,const Journal &j){
        return send(L"POST","/api/session/"+id+"/sync",{{"currentTime",Json(j.local.ms/1000.)},
            {"duration",Json(ed.duration/1000.)},{"timeListened",Json(double(j.frames)/CLIP_RATE)}});
    }
    bool finish(const Edition &ed,const Progress &p){
        return send(L"PATCH","/api/me/progress/"+ed.item,{{"isFinished",Json(p.finished)},
            {"duration",Json(ed.duration/1000.)},{"currentTime",Json(p.ms/1000.)},
            {"progress",Json(p.finished?1.:double(p.ms)/ed.duration)}});
    }
};
}
