/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "discovery.h"
#include <map>
#include <string>
#include <vector>
#include <cstdlib>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
struct sqlite3;
class ListeningStore {
    using Callback=int(*)(void*,int,char**,char**);
    sqlite3 *db=nullptr;
    int (*open_db)(const char*,sqlite3**)=nullptr;
    int (*close_db)(sqlite3*)=nullptr;
    int (*exec_db)(sqlite3*,const char*,Callback,void*,char**)=nullptr;
    bool query(const std::string &sql,Callback cb=nullptr,void *arg=nullptr){
        return db && exec_db(db,sql.c_str(),cb,arg,nullptr)==0;
    }
    static std::string literal(const std::string &s){
        static const char digits[]="0123456789abcdef";
        std::string result="CAST(X'";result.reserve(17+s.size()*2);
        for(unsigned char c:s){result+=digits[c>>4];result+=digits[c&15];}
        return result+"' AS TEXT)";
    }
public:
    bool open(const std::string &path){
        if(db)return true;
#ifdef _WIN32
        static HMODULE lib=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto sym=[&](const char *n){return lib?GetProcAddress(lib,n):nullptr;};
#else
        static void *lib=dlopen("libsqlite3.so.0",RTLD_NOW|RTLD_LOCAL);
        auto sym=[&](const char *n){return lib?dlsym(lib,n):nullptr;};
#endif
        open_db=reinterpret_cast<decltype(open_db)>(sym("sqlite3_open"));
        close_db=reinterpret_cast<decltype(close_db)>(sym("sqlite3_close"));
        exec_db=reinterpret_cast<decltype(exec_db)>(sym("sqlite3_exec"));
        if(!open_db || !close_db || !exec_db)return false;
        if(open_db(path.c_str(),&db) || !query("PRAGMA busy_timeout=1000;PRAGMA secure_delete=ON;"
            "BEGIN;CREATE TABLE IF NOT EXISTS options(enabled INTEGER NOT NULL);"
            "INSERT INTO options SELECT 0 WHERE NOT EXISTS(SELECT 1 FROM options);"
            "CREATE TABLE IF NOT EXISTS editions(id TEXT PRIMARY KEY,artist TEXT DEFAULT '',plays INTEGER DEFAULT 0,"
            "seconds INTEGER DEFAULT 0,last INTEGER DEFAULT 0,draw INTEGER DEFAULT 0,fav INTEGER DEFAULT 0,completed INTEGER DEFAULT 0);"
            "CREATE TABLE IF NOT EXISTS tracks(id TEXT,edition TEXT,plays INTEGER,seconds INTEGER,last INTEGER,PRIMARY KEY(id,edition));COMMIT;")){
            if(db)close_db(db);db=nullptr;return false;
        }
        return true;
    }
    ~ListeningStore(){if(db)close_db(db);}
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
