// SPDX-License-Identifier: GPL-3.0-or-later
using AlbumKey=std::pair<wstring,string>;
static std::map<AlbumKey,std::shared_ptr<Query>> lookups;
static HTREEITEM viewing;
static std::vector<wstring> visible;
static std::shared_ptr<Query> lookup(const AlbumKey &key){
    auto found=lookups.find(key);if(found!=lookups.end())return found->second;
    auto q=std::make_shared<Query>();q->key=key.first;q->album_id=key.second;
    if(!load_login(*q)){q->status=L"Sign in under Sources > your server > Add / refresh library once.";q->done=true;}
    else{
        auto arg=new std::shared_ptr<Query>(q);
        HANDLE t=CreateThread(nullptr,0,worker,arg,0,nullptr);
        if(t)CloseHandle(t);else{delete arg;q->status=L"Could not start album lookup.";q->done=true;}
    }
    lookups[key]=q;return q;
}
extern "C" void nav_view(HTREEITEM item){
    visible.clear();viewing=item;
    auto leaf=leaves.find(item);if(leaf==leaves.end())return;
    auto it=lookups.find(leaf->second);
    if(it!=lookups.end() && it->second->done && !it->second->ok)lookups.erase(it);
    lookup(leaf->second);
}
extern "C" bool nav_poll(HWND list,HWND info){
    auto it=leaves.find(viewing);if(it==leaves.end())return false;
    auto q=lookup(it->second);
    if(!q->done){SetWindowTextW(info,L"Loading FLAC tracks over HTTPS…");return false;}
    viewing=nullptr;
    if(!q->ok || q->songs.empty()){SetWindowTextW(info,q->ok?L"No original FLAC or MP3 tracks in this album.":q->status.c_str());return false;}
    visible=q->songs;
    for(size_t i=0;i<visible.size();i++){
        wstring label=track_caption(visible[i].c_str());
        label.resize(caption_length(label.c_str()));
        auto meta=q->qualities[i];
        if(mp3_path(visible[i].c_str()))label+=L"   ·   MP3";
        else if(meta.bits && meta.rate){wchar_t quality[64];swprintf(quality,64,L"   ·   %u-bit / %g kHz",meta.bits,meta.rate/1000.0);label+=quality;}
        auto row=SendMessageW(list,LB_INSERTSTRING,(WPARAM)-1,(LPARAM)label.c_str());
        if(row>=0)SendMessageW(list,LB_SETITEMDATA,row,i+1);
    }
    SendMessageW(list,LB_SETCURSEL,0,0);SetWindowTextW(info,L"Server · original audio over HTTPS");return true;
}
extern "C" const wchar_t *nav_row(HWND list,int row){
    auto i=SendMessageW(list,LB_GETITEMDATA,row,0);
    return i>0 && (size_t)i<=visible.size()?visible[i-1].c_str():nullptr;
}
bool nav_prepare(HTREEITEM album,wstring &key,string &id){
    auto it=leaves.find(album);if(it==leaves.end())return false;
    key=it->second.first;id=it->second.second;return true;
}
int nav_paths(const wstring &key,const string &id,std::vector<wstring> &paths){
    auto q=lookup({key,id});if(!q->done)return 0;
    if(!q->ok || q->songs.empty())return -1;
    paths=q->songs;return 1;
}
#include "stream_window.h"
#include "stream_lights.h"
static std::atomic<int> playback_link{LINK_IDLE};
extern "C" int stream_light_state(){return playback_link.load();}
extern "C" void clear_stream_lights(){playback_link=LINK_IDLE;}
static bool open_audio_request(Query &q,Request &r){
    playback_link=LINK_OPENING;
    if(!open_request(q,r)){
        q.gatewayFailed=r.proxy;
        playback_link=!_wcsnicmp(q.url.c_str(),L"http://",7)?LINK_HTTP_BLOCKED:
            r.tls_error?LINK_TLS_ERROR:(r.proxy && !r.status)?LINK_PROXY_FAILED:LINK_FAILED;
        return false;
    }
    q.requestedAudio=true;
    PCCERT_CONTEXT cert=nullptr;
    DWORD size=sizeof(cert);
    bool has_cert=r.protected_handle || (WinHttpQueryOption(r.req.h,WINHTTP_OPTION_SERVER_CERT_CONTEXT,&cert,&size) && cert);
    playback_link=has_cert?LINK_HTTPS:LINK_UNKNOWN_TLS;
    if(cert)CertFreeCertificateContext(cert);
    return true;
}
#include "cache_read.inc"
struct Stream{
    CachedInput cached;
    std::unique_ptr<Request> request;
    Query query;
    HANDLE stop;
    StreamWindow window;
    bool restart(){
        if(WaitForSingleObject(stop,0)==WAIT_OBJECT_0)return false;
        auto next=std::make_unique<Request>();
        if(!open_audio_request(query,*next))return false;
        request=std::move(next);return true;
    }
    size_t receive(unsigned char *dst,size_t size){
        DWORD got=0;
        if(WaitForSingleObject(stop,0)==WAIT_OBJECT_0)return 0;
        if(!request->read(dst,(DWORD)size,&got)){playback_link=request->proxy?LINK_PROXY_FAILED:LINK_FAILED;return 0;}
        if(size && !got)playback_link=LINK_DONE;
        return got;
    }
};
extern "C" size_t nav_read(void *p,void *out,size_t n){
    auto &s=*(Stream*)p;
    if(s.cached.active())return s.cached.read(out,n);
    return s.window.read(out,n,[&](auto dst,auto size){return s.receive(dst,size);});
}
extern "C" bool nav_seek(void *p,int offset,int origin){
    auto &s=*(Stream*)p;
    if(s.cached.active())return s.cached.seek(offset,origin);
    if(origin==2)return false;
    int64_t pos=(origin==0?0:(int64_t)s.window.pos)+(int64_t)offset;
    return pos>=0 && s.window.seek(pos,[&](auto dst,auto size){return s.receive(dst,size);},[&]{return s.restart();});
}
extern "C" void *nav_stream(const wchar_t *path,HANDLE stop){
    NavRef ref;if(!nav_ref(path,ref))return nullptr;
    auto s=std::make_unique<Stream>();s->stop=stop;s->query.key=ref.key;s->query.song_id=ref.id;
    unsigned char signature[4];
    playback_link=LINK_OPENING;buffered=-1;
    if(!load_login(s->query)){playback_link=LINK_FAILED;return nullptr;}
    bool cached=prepare_cache(s->query,stop,s->cached,s->request,mp3_path(path));
    if(!cached)buffered=-1;
    // A failed gateway request must not be retried as a fresh stream.
    if(!cached && s->query.gatewayFailed)return nullptr;
    if(WaitForSingleObject(stop,0)==WAIT_OBJECT_0 || (!cached && !s->request && !s->restart()) || nav_read(s.get(),signature,4)!=4 ||
       !audio_prefix(signature,mp3_path(path)) || !nav_seek(s.get(),0,0))return nullptr;
    if(s->query.vaulted && s->query.requestedAudio)vault_used(music_account(s->query.key,s->query.ampache,s->query.user,s->query.url));
    return s.release();
}
extern "C" size_t nav_pos(void *p){auto &s=*(Stream*)p;return s.cached.active()?s.cached.pos:s.window.pos;}
extern "C" void nav_close(void *p){delete (Stream*)p;buffered=-1;
    int state=playback_link.load();if(state==LINK_HTTPS || state==LINK_UNKNOWN_TLS)playback_link=LINK_DONE;}

#include "roulette.h"
extern "C" int nav_roulette_catalog(Roulette *r){
    for(auto &[h,s]:sources){
        auto key=s.file.stem().wstring(),label=(s.catalog.ampache?L"Ampache · ":L"Navidrome · ")+wide(s.catalog.url);
        for(auto &a:s.catalog.albums){
            if(!roulette_remote(r,key.c_str(),a.id.c_str(),a.title.c_str(),label.c_str(),a.genre.c_str()))return 0;
            roulette_remote_details(r,s.catalog.ampache?D_AMPACHE:D_NAVIDROME,a.artist.c_str(),a.year);
        }
    }
    return 1;
}
extern "C" int nav_roulette_songs(const wchar_t *key,const char *id,int (*append)(const wchar_t*)){
    auto q=lookup({key,id});
    if(!q->done)return 0;
    if(!q->ok || q->songs.empty())return -1;
    for(auto &s:q->songs)if(!append(s.c_str()))return -1;
    return 1;
}

extern "C" int nav_bawk_tags(const wchar_t *track,wchar_t *artist,wchar_t *title,wchar_t *album){
    std::lock_guard<std::mutex> guard(quality_lock);
    auto t=bawk_fm::cached(track,track_albums,lookups);
    if(!t)return 0;
    wcscpy(artist,t->artist.c_str());
    wcscpy(title,t->title.c_str());
    wcscpy(album,t->album.c_str());
    return 1;
}
extern "C" unsigned nav_history_album_size(const wchar_t *track){
    NavRef ref;if(!nav_ref(track,ref))return 0;
    std::lock_guard<std::mutex> guard(quality_lock);
    auto album=track_albums.find({ref.key,ref.id});if(album==track_albums.end())return 0;
    auto q=lookups.find({ref.key,album->second});
    return q!=lookups.end() && q->second->done && q->second->ok?(unsigned)q->second->songs.size():0;
}
