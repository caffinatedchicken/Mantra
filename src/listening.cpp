/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <set>
#include <ctime>
#include <cwctype>
#include "shield_storage.h"
#include "listening_api.h"
#include "listening_store.h"
#include "nav_ref.h"
#include "album_tags.h"
extern "C" int nav_skin_album(const wchar_t*,wchar_t*,size_t);
namespace fs=std::filesystem;
static ListeningStore store;
static bool collecting=false,opened=false;
static std::string utf(const std::wstring &s){
    if(s.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
    std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),out.data(),n,nullptr,nullptr);return out;
}
static std::wstring wide(const char *s){
    int n=MultiByteToWideChar(CP_UTF8,0,s,-1,nullptr,0);
    std::wstring out(n,0);if(n){MultiByteToWideChar(CP_UTF8,0,s,-1,out.data(),n);out.pop_back();}return out;
}
int listening_open(){
    if(opened)return 1;
    wchar_t home[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,home)))return 0;
    auto folder=fs::path(home)/L"MANTRA",path=folder/L"listening.sqlite3";
    if(!shield_plain_local(path.c_str()))return 0;
    std::error_code ec;fs::create_directories(folder,ec);
    if(ec || !store.open(path.u8string()))return 0;
    opened=true;collecting=store.enabled();return 1;
}
struct TrackVisit {
    std::wstring path,artist;
    unsigned generation=0,rate=0;
    uint64_t frame=0,total=0,wall=0,heard=0;
    bool started_at_beginning=false,linear=true;
    std::map<uint64_t,uint64_t> coverage;uint64_t unique=0;
};
static TrackVisit visit;
static bool seeking=false;
static std::string session_album;
static std::set<std::string> finished;
static void reset_album(){session_album.clear();finished.clear();}
int listening_enabled(){return collecting;}
int listening_enable(int on){
    if(!listening_open() || !store.enable(on!=0))return 0;
    collecting=on!=0;visit={};reset_album();return 1;
}
int listening_clear(){
    if(!listening_open() || !store.clear())return 0;
    visit={};reset_album();return 1;
}
int listening_load(Roulette *r){
    ListeningStore::Snapshot rows;
    if(!listening_open() || !store.snapshot(rows))return 0;
    for(int i=0;i<roulette_count(r);i++){
        auto hit=rows.find(roulette_edition_id(r,i));roulette_stats(r,i,hit==rows.end()?ListeningStats{}:hit->second);
    }
    return 1;
}
int listening_mark(Roulette *r,int row,int favourite){
    return collecting && row>=0 && store.mark(roulette_edition_id(r,row),favourite!=0,std::time(nullptr));
}
extern "C" unsigned nav_history_album_size(const wchar_t *);
static void flush_visit(){
    if(!collecting || !visit.rate || visit.unique/visit.rate<10 ||
       (visit.unique/visit.rate<30 && visit.unique<visit.total/2))return;
    std::string album,track;unsigned count=0;
    NavRef ref;
    if(nav_ref(visit.path,ref)){
        wchar_t id[32768];if(!nav_skin_album(visit.path.c_str(),id,32768))return;
        album="remote:"+utf(id);track=utf(ref.key)+"/"+ref.id;
        count=nav_history_album_size(visit.path.c_str());
    }else{
        auto path=fs::path(visit.path).lexically_normal().wstring();
        std::transform(path.begin(),path.end(),path.begin(),::towlower);
        track=utf(path);album="local:"+fs::path(path).parent_path().u8string();
        LocalStorageAccess access;
        if(access.allows(fs::path(path))){
            AlbumTags tags{};auto *f=drflac_open_file_with_metadata_w(path.c_str(),album_tags,&tags,nullptr);
            if(f){drflac_close(f);char *end;long n=strtol(tags.track_total,&end,10);
                if(!*end && n>0 && n<=10000 && (!*tags.disc_total || !strcmp(tags.disc_total,"1")))count=(unsigned)n;}
        }
    }
    if(session_album!=album){reset_album();session_album=album;}
    bool complete=visit.linear && visit.started_at_beginning && visit.unique>=visit.total-visit.total/10;
    if(complete)finished.insert(track);else finished.clear();
    bool completed=count && finished.size()==count;
    store.play(album,utf(visit.artist),track,(unsigned)(visit.heard/visit.rate),completed,std::time(nullptr));
    if(completed)finished.clear();
}
void listening_seek(){seeking=true;visit.linear=false;}
void listening_finish(){
    if(seeking){seeking=false;visit.generation=0;return;}
    flush_visit();visit={};
}
static void cover_range(uint64_t a,uint64_t b){
    auto &ranges=visit.coverage;auto at=ranges.lower_bound(a);
    if(at!=ranges.begin() && std::prev(at)->second>=a)--at;
    while(at!=ranges.end() && at->first<=b){
        a=std::min(a,at->first);b=std::max(b,at->second);
        visit.unique-=at->second-at->first;at=ranges.erase(at);
    }
    visit.unique+=b-a;ranges.emplace_hint(at,a,b);
}
void listening_tick(const wchar_t *path,const wchar_t *artist,unsigned generation,unsigned rate,uint64_t frame,uint64_t total,uint64_t now){
    if(!collecting || !rate || !total || !path || !*path)return;
    if(!visit.generation && visit.path==path && visit.rate==rate){
        visit.generation=generation;visit.frame=frame;visit.wall=now;return;
    }
    if(visit.path!=path || visit.generation!=generation || visit.rate!=rate){
        listening_finish();visit.path=path;visit.artist=artist;visit.rate=rate;visit.generation=generation;
        visit.frame=frame;visit.total=total;visit.wall=now;visit.started_at_beginning=frame<rate;
        return;
    }
    if(frame>visit.frame && frame-visit.frame<=(now-visit.wall+1000)*rate/1000){
        cover_range(visit.frame,frame);visit.heard+=frame-visit.frame;
    }
    else if(frame!=visit.frame)visit.linear=false;
    visit.frame=frame;visit.wall=now;
}
int listening_inspect(void (*append)(const wchar_t*,void*),void *ctx){
    if(!listening_open())return 0;
    struct View {decltype(append) fn;void *ctx;} view{append,ctx};
    return store.inspect([](void *p,int,char **v,char**){
        auto &view=*static_cast<View*>(p);
        auto line=wide(v[1])+L"  |  "+wide(v[2])+L" plays  |  "+wide(v[3])+L" seconds  |  ";
        time_t t=atoll(v[4]);struct tm stamp={};wchar_t when[40]=L"";
        if(!localtime_s(&stamp,&t))wcsftime(when,40,L"%Y-%m-%d %H:%M",&stamp);
        view.fn((line+when).c_str(),view.ctx);return 0;
    },&view);
}

#include "story_store.h"
static bool story_database(StoryStore &library){
    wchar_t home[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,home)))return false;
    auto folder=fs::path(home)/L"MANTRA",path=folder/L"soundtracks.sqlite3";
    if(!shield_plain_local(path.c_str()))return false;
    fs::create_directories(folder);
    return shield_plain_local(path.c_str()) && library.open(path.u8string());
}
static bool story_name(const char *src,wchar_t *out){
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,src,-1,out,CLIP_NAME)>1;
}
static std::string story_key(const WCHAR *identity,unsigned duration){
    auto id=utf(identity);
    return id.empty()?id:id+"/"+std::to_string(duration);
}
int story_read(const WCHAR *identity,unsigned duration,StoryCatalog *catalog,StoryTimeline *out){
    try{
        StoryStore db;
        return story_database(db) && db.read(story_key(identity,duration),duration,*catalog,*out,story_name);
    }catch(...){return 0;}
}
int story_write(const WCHAR *identity,unsigned duration,const StoryTimeline *s){
    try{
        StoryStore db;
        return story_database(db) && db.save(story_key(identity,duration),duration,*s);
    }catch(...){return 0;}
}
int story_register(const StoryTrack *track){
    try{
        StoryStore db;
        return story_database(db) && db.add(*track,utf(track->name));
    }catch(...){return 0;}
}

int story_read_discards(const WCHAR *identity,unsigned duration,const StoryProposal *p,unsigned char *hidden,size_t count){
    try{StoryStore db;return story_database(db) && db.discarded(story_key(identity,duration),p,hidden,count);}
    catch(...){return 0;}
}
int story_write_discard(const WCHAR *identity,unsigned duration,unsigned ms,int place){
    try{StoryStore db;return ms<duration && story_database(db) && db.discard(story_key(identity,duration),ms,place);}
    catch(...){return 0;}
}
int story_clear_discards(const WCHAR *identity,unsigned duration){
    try{StoryStore db;return story_database(db) && db.clear_discards(story_key(identity,duration));}
    catch(...){return 0;}
}
