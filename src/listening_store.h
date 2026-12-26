/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "discovery.h"
#include "local_sqlite.h"
class ListeningStore : private LocalSqlite {
public:
    bool open(const std::string &path){
        return connect(path,
            "BEGIN;CREATE TABLE IF NOT EXISTS options(enabled INTEGER NOT NULL);"
            "INSERT INTO options SELECT 0 WHERE NOT EXISTS(SELECT 1 FROM options);"
            "CREATE TABLE IF NOT EXISTS editions(id TEXT PRIMARY KEY,artist TEXT DEFAULT '',plays INTEGER DEFAULT 0,"
            "seconds INTEGER DEFAULT 0,last INTEGER DEFAULT 0,draw INTEGER DEFAULT 0,fav INTEGER DEFAULT 0,completed INTEGER DEFAULT 0);"
            "CREATE TABLE IF NOT EXISTS tracks(id TEXT,edition TEXT,plays INTEGER,seconds INTEGER,last INTEGER,PRIMARY KEY(id,edition));COMMIT;");
    }
    bool enabled(){
        int on=0;query("SELECT enabled FROM options",[](void *p,int,char **v,char**){*(int*)p=atoi(v[0]);return 0;},&on);return on!=0;
    }
    bool enable(bool on){return query(on?"UPDATE options SET enabled=1":"UPDATE options SET enabled=0");}
    bool clear(){return query("BEGIN IMMEDIATE;DELETE FROM tracks;DELETE FROM editions;COMMIT;") || (query("ROLLBACK"),false);}
    bool mark(const std::string &id,bool favourite,int64_t now){
        auto key=literal(id);
        auto sql="BEGIN IMMEDIATE;INSERT OR IGNORE INTO editions(id) SELECT "+key+" WHERE (SELECT enabled FROM options);";
        sql+="UPDATE editions SET "+(favourite?std::string("fav=1-fav"):"draw="+std::to_string(now))+" WHERE id="+key+" AND (SELECT enabled FROM options);COMMIT;";
        if(query(sql))return true;query("ROLLBACK");return false;
    }
    bool play(const std::string &album,const std::string &artist,const std::string &track,
              unsigned seconds,bool completed_album,int64_t now){
        auto key=literal(album),song=literal(track),stamp=std::to_string(now),duration=std::to_string(seconds);
        std::string sql="BEGIN IMMEDIATE;INSERT OR IGNORE INTO editions(id) SELECT "+key+" WHERE (SELECT enabled FROM options);";
        sql+="UPDATE editions SET artist="+literal(artist)+",plays=plays+1,seconds=seconds+"+duration+",last="+stamp+
             ",completed=completed+"+(completed_album?"1":"0")+" WHERE id="+key+" AND (SELECT enabled FROM options);";
        sql+="INSERT OR IGNORE INTO tracks SELECT "+song+","+key+",0,0,0 WHERE (SELECT enabled FROM options);";
        sql+="UPDATE tracks SET plays=plays+1,seconds=seconds+"+duration+",last="+stamp+" WHERE id="+song+
             " AND edition="+key+" AND (SELECT enabled FROM options);COMMIT;";
        if(query(sql))return true;query("ROLLBACK");return false;
    }
    using Snapshot=std::map<std::string,ListeningStats>;
    bool snapshot(Snapshot &out){
        Snapshot current;
        bool ok=query("SELECT id,plays,seconds,completed,last,draw,fav FROM editions",[](void *p,int,char **v,char**){
            (*static_cast<Snapshot*>(p))[v[0]]={strtoull(v[1],nullptr,10),strtoull(v[2],nullptr,10),
                strtoull(v[3],nullptr,10),atoll(v[4]),atoll(v[5]),atoi(v[6])};return 0;
        },&current);
        if(ok)out.swap(current);return ok;
    }
    bool inspect(Callback cb,void *ctx){return query("SELECT edition,id,plays,seconds,last FROM tracks ORDER BY last DESC",cb,ctx);}
};
