/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "roulette.h"
#include "album_tags.h"
#include <filesystem>
#include <atomic>
#include <vector>
#include <set>
#include <map>
#include <random>
#include <algorithm>
#include <cwctype>
#ifdef _WIN32
#include <windows.h>
#include "shield_storage.h"
#endif
namespace fs=std::filesystem;
#include "discovery_edition.h"
struct Edition : DiscoveryEdition {std::wstring path,sample,server;uint64_t offset=0;unsigned bytes=0,bits=0,rate=0;std::string title,id;std::vector<int> genres;};
struct Roulette {
    std::atomic<unsigned> refs{1};
    std::atomic<bool> cancelled{false};
    std::vector<fs::path> roots;
    std::vector<Edition> albums;
    std::vector<std::string> genres;
    std::map<std::string,int> genre_ids;
};
Roulette *roulette_create(){try{return new Roulette;}catch(...){return nullptr;}}
void roulette_retain(Roulette *r){r->refs.fetch_add(1);}
void roulette_cancel(Roulette *r){if(r)r->cancelled.store(true);}
void roulette_free(Roulette *r){if(r && r->refs.fetch_sub(1)==1)delete r;}
int roulette_root(Roulette *r,const wchar_t *p){try{r->roots.emplace_back(p);return 1;}catch(...){return 0;}}
static std::wstring key(const fs::path &p){
    auto name=p.lexically_normal().wstring();
#ifdef _WIN32
    std::transform(name.begin(),name.end(),name.begin(),::towlower);
#endif
    return name;
}
static std::string fold(std::string text){
    for(char &c:text)if(c>='A' && c<='Z')c+=32;
    return text;
}
static void add_genres(Roulette &r,Edition &e,std::string values){
    size_t start=0;
    while(start<values.size()){
        auto end=values.find(';',start);
        auto tag=values.substr(start,end-start);
        auto first=tag.find_first_not_of(" \t");
        if(first!=std::string::npos){
            tag=tag.substr(first,tag.find_last_not_of(" \t")-first+1);
            auto inserted=r.genre_ids.emplace(fold(tag),int(r.genres.size()));
            if(inserted.second)r.genres.push_back(tag);
            e.genres.push_back(inserted.first->second);
        }
        if(end==std::string::npos)break;
        start=end+1;
    }
}
int roulette_remote(Roulette *r,const wchar_t *key,const char *id,const char *title,const wchar_t *label,const char *genre){
    try{
        Edition e;e.server=key;e.id=id;e.title=title;e.path=label;e.library=D_NAVIDROME;e.album=title;e.edition="remote:"+fs::path(key).u8string()+"/"+id;add_genres(*r,e,genre);
        r->albums.push_back(std::move(e));return 1;
    }catch(...){return 0;}
}
void roulette_remote_details(Roulette *r,int library,const char *artist,int year){
    auto &e=r->albums.back();e.library=library;e.artist=artist;e.year=year;
}
const char *roulette_edition_id(const Roulette *r,int i){return r->albums[i].edition.c_str();}
const char *roulette_artist(const Roulette *r,int i){return r->albums[i].artist.c_str();}
ListeningStats roulette_get_stats(const Roulette *r,int i){return r->albums[i].history;}
void roulette_stats(Roulette *r,int i,ListeningStats stats){r->albums[i].history=stats;}
const wchar_t *roulette_server(const Roulette *r,int i){return r->albums[i].server.c_str();}
const char *roulette_album_id(const Roulette *r,int i){return r->albums[i].id.c_str();}
struct EditionTags {AlbumTags tags{};uint64_t offset=0;unsigned bytes=0;bool front=false;};
static void edition_tags(void *ctx,drflac_metadata *metadata){
    auto &e=*static_cast<EditionTags*>(ctx);
    album_tags(&e.tags,metadata);
    if(metadata->type!=DRFLAC_METADATA_BLOCK_TYPE_PICTURE)return;
    auto &p=metadata->data.picture;
    if(!p.pictureDataOffset || !p.pictureDataSize || p.pictureDataSize>16*1024*1024)return;
    if(!e.bytes || (!e.front && p.type==3)){
        e.offset=p.pictureDataOffset;e.bytes=p.pictureDataSize;e.front=p.type==3;
    }
}
static int positive_tag(const char *text){
    if(!*text)return 0;char *end=nullptr;long n=std::strtol(text,&end,10);
    return !*end && n>0 && n<=10000?(int)n:0;
}
static bool complete_edition(Roulette *r,const std::vector<fs::path> &files,const AlbumTags &sample){
    int expected=positive_tag(sample.track_total);
    if(!expected || files.size()!=(size_t)expected || !*sample.album ||
       (*sample.disc_total && positive_tag(sample.disc_total)!=1))return false;
    std::set<int> seen;
    for(const auto &file:files){
        if(r->cancelled.load())return false;
        AlbumTags tags{};
#ifdef _WIN32
        LocalStorageAccess access;if(!access.allows(file))return false;
        auto *flac=drflac_open_file_with_metadata_w(file.c_str(),album_tags,&tags,nullptr);
#else
        auto *flac=drflac_open_file_with_metadata(file.c_str(),album_tags,&tags,nullptr);
#endif
        if(!flac)return false;drflac_close(flac);
        std::string number=tags.track_number;number=number.substr(0,number.find('/'));
        int track=positive_tag(number.c_str());
        if(track<1 || track>expected || strcmp(tags.album,sample.album) ||
           strcmp(tags.artist,sample.artist) || !seen.insert(track).second)return false;
    }
    return true;
}
int roulette_scan(Roulette *r,int (*cancelled)()){
    try{
        std::vector<fs::path> pending=r->roots;
        std::set<std::wstring> visited;
        while(!pending.empty()){
            if((cancelled && cancelled()) || r->cancelled.load())return 0;
            auto folder=std::move(pending.back());pending.pop_back();
            if(!visited.insert(key(folder)).second)continue;
#ifdef _WIN32
            LocalStorageAccess access;
            if(!access.allows(folder))continue;
#endif
            std::error_code ec;
            fs::path sample;std::vector<fs::path> files;
            for(fs::directory_iterator it(folder,fs::directory_options::skip_permission_denied,ec),end;!ec && it!=end;it.increment(ec)){
                if((cancelled && cancelled()) || r->cancelled.load())return 0;
                const auto &p=it->path();
                std::error_code error;
#ifdef _WIN32
                // Inspect the entry itself before asking filesystem to follow its target.
                DWORD attr=GetFileAttributesW(p.c_str());
                if(attr==INVALID_FILE_ATTRIBUTES)continue;
                if((attr&FILE_ATTRIBUTE_REPARSE_POINT) &&
                   ((attr&FILE_ATTRIBUTE_DIRECTORY) || !access.allows(p)))continue;
#endif
                if(it->is_directory(error)){
                    if(!it->is_symlink(error))pending.push_back(p);
                }else if(it->is_regular_file(error) && fold(p.extension().u8string())==".flac"){
                    files.push_back(p);if(sample.empty() || p.filename()<sample.filename())sample=p;
                }
            }
            if(r->cancelled.load())return 0;
            if(sample.empty())continue;
            EditionTags info;auto &tags=info.tags;
#ifdef _WIN32
            if(!access.allows(sample))continue;
            drflac *flac=drflac_open_file_with_metadata_w(sample.c_str(),edition_tags,&info,nullptr);
#else
            drflac *flac=drflac_open_file_with_metadata(sample.c_str(),edition_tags,&info,nullptr);
#endif
            Edition e;
            if(flac){e.bits=flac->bitsPerSample;e.rate=flac->sampleRate;drflac_close(flac); }
            if(r->cancelled.load())return 0;
            e.path=folder.wstring();e.sample=sample.wstring();e.offset=info.offset;e.bytes=info.bytes;
            e.edition="local:"+fs::path(key(folder)).u8string();e.artist=tags.artist;
            e.album=*tags.album?std::string(tags.album):folder.filename().u8string();
            std::string date=tags.date;
            if(date.size()>=4 && date.substr(0,4).find_first_not_of("0123456789")==date.npos &&
               (date.size()==4 || date[4]=='-'))e.year=std::atoi(date.substr(0,4).c_str());
            auto medium=fold(tags.medium);
            if(medium=="cd" || medium=="compact disc")e.medium=D_CD;
            else if(medium=="vinyl" || medium=="lp")e.medium=D_RECORD;
            else if(medium=="sacd" || medium=="super audio cd")e.medium=D_SACD;
            e.complete=complete_edition(r,files,tags);
            add_genres(*r,e,tags.subgenre);
            if(*tags.artist)e.title=std::string(tags.artist)+" — ";
            e.title+=*tags.album?std::string(tags.album):folder.filename().u8string();
            add_genres(*r,e,tags.genre);
            r->albums.push_back(std::move(e));
        }
        return 1;
    }catch(...){return -1;}
}
void roulette_resolution(const Roulette *r,int i,unsigned *bits,unsigned *rate){*bits=r->albums[i].bits;*rate=r->albums[i].rate;}
int roulette_count(const Roulette *r){return int(r->albums.size());}
int roulette_genres(const Roulette *r){return int(r->genres.size());}
const char *roulette_genre(const Roulette *r,int i){return r->genres[i].c_str();}
const char *roulette_title(const Roulette *r,int i){return r->albums[i].title.c_str();}
const wchar_t *roulette_path(const Roulette *r,int i){return r->albums[i].path.c_str();}
int roulette_draw(const Roulette *r,int genre,int previous,unsigned *seed){
    std::minstd_rand rng(*seed);
    int chosen=-1,eligible=0;
    bool previous_matches=false;
    for(size_t i=0;i<r->albums.size();i++){
        const auto &g=r->albums[i].genres;
        if(genre>=0 && std::find(g.begin(),g.end(),genre)==g.end())continue;
        if(int(i)==previous){previous_matches=true;continue;}
        if(std::uniform_int_distribution<int>(1,++eligible)(rng)==1)chosen=int(i);
    }
    *seed=rng();
    return chosen<0 && previous_matches?previous:chosen;
}

const wchar_t *roulette_art(const Roulette *r,int i,uint64_t *offset,unsigned *bytes){
    const auto &e=r->albums[i];*offset=e.offset;*bytes=e.bytes;return e.sample.c_str();
}

#include "discovery_select.h"
