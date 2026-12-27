// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "local_sqlite.h"
#include "story_proposal.h"
#include <limits.h>
#include <charconv>

// This database is independent of opt-in listening history. No book text,
// audio, account, URL or original pathname is stored here.
class StoryStore : private LocalSqlite {
    static int number(const char *v){
        if(!v || !*v)return -1;
        int n=0;auto end=v+strlen(v);
        auto r=std::from_chars(v,end,n);
        return r.ec==std::errc{} && r.ptr==end && n>=0?n:-1;
    }
    static bool milliseconds(const char *v,unsigned &n){
        if(!v || !*v)return false;
        auto end=v+strlen(v);auto r=std::from_chars(v,end,n);
        return r.ec==std::errc{} && r.ptr==end;
    }
    static StoryTags tags(char **v){return {number(v[0]),number(v[1]),number(v[2]),number(v[3])};}
    static std::string pack(StoryTags t){
        using std::to_string;
        return to_string(t.place)+","+to_string(t.mood)+","+to_string(t.energy)+","+to_string(t.style);
    }
public:
    bool open(const std::string &path){
        return connect(path,"PRAGMA trusted_schema=OFF;BEGIN;"
          "CREATE TABLE IF NOT EXISTS tracks(id INTEGER PRIMARY KEY,name TEXT UNIQUE NOT NULL,bed INTEGER,frames INTEGER,"
          "hash TEXT,place INTEGER,mood INTEGER,energy INTEGER,style INTEGER,provider TEXT DEFAULT 'local',rights TEXT DEFAULT 'unverified');"
          "CREATE TABLE IF NOT EXISTS scores(book TEXT,ms INTEGER,music INTEGER,bed INTEGER,place INTEGER,mood INTEGER,"
          "energy INTEGER,style INTEGER,PRIMARY KEY(book,ms));"
          "CREATE TABLE IF NOT EXISTS story_discards(book TEXT,ms INTEGER,place INTEGER,PRIMARY KEY(book,ms,place));COMMIT;");
    }
    bool add(const StoryTrack &t,const std::string &name){
        if(name.empty() || !story_tags_valid(t.tags) || (unsigned)t.bed>1 || !t.frames ||
           t.frames>CLIP_RATE*STORY_SECONDS || strlen(t.hash)!=64)return false;
        using std::to_string;
        return query("INSERT INTO tracks(name,bed,frames,hash,place,mood,energy,style) VALUES("+literal(name)+","+
            to_string(t.bed)+","+to_string(t.frames)+","+literal(t.hash)+","+pack(t.tags)+");");
    }
    using Decode=bool(*)(const char*,wchar_t*);
    bool read(const std::string &key,unsigned duration,StoryCatalog &c,StoryTimeline &s,Decode decode){
        c.count=s.count=0;
        struct Load {StoryCatalog &c;StoryTimeline &s;unsigned duration;Decode decode;} load{c,s,duration,decode};
        if(key.empty() || !query("SELECT id,name,bed,frames,hash,place,mood,energy,style,"
             "(SELECT count(*) FROM scores WHERE music=tracks.id OR bed=tracks.id) FROM tracks ORDER BY id LIMIT "+
             std::to_string(ST_TRACKS+1),[](void *a,int,char **v,char**){
            auto &x=*static_cast<Load*>(a);
            if(x.c.count==ST_TRACKS)return 1;
            auto &t=x.c.tracks[x.c.count++];
            t.id=number(v[0]);t.bed=number(v[2]);t.frames=number(v[3]);t.tags=tags(v+5);t.uses=number(v[9]);
            if(t.id<=0 || (unsigned)t.bed>1 || !t.frames || t.frames>CLIP_RATE*STORY_SECONDS ||
               !v[1] || !x.decode(v[1],t.name) || !clip_name_valid(t.name) || !story_tags_valid(t.tags) ||
               !v[4] || strlen(v[4])!=64 || t.uses<0)return 1;
            memcpy(t.hash,v[4],65);return 0;
        },&load))return false;
        return query("SELECT ms,music,bed,place,mood,energy,style FROM scores WHERE book="+literal(key)+" ORDER BY ms",
            [](void *a,int,char **v,char**){
                auto &x=*static_cast<Load*>(a);
                unsigned ms;if(!milliseconds(v[0],ms))return 1;
                StoryCue cue{ms,tags(v+3),number(v[1]),number(v[2])};
                return story_put(&x.s,cue,x.duration)<0?1:0;
            },&load);
    }
    bool discard(const std::string &key,unsigned ms,int place){
        return !key.empty() && (unsigned)place<WP_SILENCE &&
            query("INSERT OR IGNORE INTO story_discards VALUES("+literal(key)+","+
                  std::to_string(ms)+","+std::to_string(place)+");");
    }
    bool clear_discards(const std::string &key){
        return !key.empty() && query("DELETE FROM story_discards WHERE book="+literal(key));
    }
    bool discarded(const std::string &key,const StoryProposal *p,unsigned char *hidden,size_t count){
        if(key.empty())return false;
        if(!count)return true;
        memset(hidden,0,count);
        struct Scan {const StoryProposal *p;unsigned char *hidden;size_t count;} scan{p,hidden,count};
        return query("SELECT ms,place FROM story_discards WHERE book="+literal(key),[](void *a,int,char **v,char**){
            auto &s=*static_cast<Scan*>(a);unsigned ms;
            if(!milliseconds(v[0],ms))return 1;
            int place=number(v[1]);if((unsigned)place>=WP_SILENCE)return 1;
            unsigned low=ms>ST_SUGGEST_CUE_RADIUS?ms-ST_SUGGEST_CUE_RADIUS:0;
            size_t lo=0,hi=s.count;
            while(lo<hi){size_t mid=lo+(hi-lo)/2;if(s.p[mid].ms<low)lo=mid+1;else hi=mid;}
            for(size_t i=lo;i<s.count && (uint64_t)s.p[i].ms<=(uint64_t)ms+ST_SUGGEST_CUE_RADIUS;i++)
                if(story_discard_matches(ms,place,s.p+i))s.hidden[i]=1;
            return 0;
        },&scan);
    }
    bool save(const std::string &key,unsigned duration,const StoryTimeline &s){
        if(key.empty() || (unsigned)s.count>ST_CUES)return false;
        auto id=literal(key);
        std::string sql="BEGIN IMMEDIATE;DELETE FROM scores WHERE book="+id+";";
        for(int i=0;i<s.count;i++){
            const StoryCue &q=s.cues[i];
            if(q.ms>=duration || (i && q.ms<=s.cues[i-1].ms) || !story_tags_valid(q.tags) ||
               q.music<0 || q.bed<0)return false;
            sql+="INSERT INTO scores VALUES("+id+","+std::to_string(q.ms)+","+std::to_string(q.music)+","+
                  std::to_string(q.bed)+","+pack(q.tags)+");";
        }
        if(query(sql+"COMMIT;"))return true;
        query("ROLLBACK");return false;
    }
};
