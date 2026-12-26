/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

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
class LocalSqlite {
protected:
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
    bool connect(const std::string &path,const std::string &schema){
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
        if(open_db(path.c_str(),&db) || !query("PRAGMA busy_timeout=1000;PRAGMA secure_delete=ON;"+schema)){
            if(db)close_db(db);
            db=nullptr;return false;
        }
        return true;
    }
    LocalSqlite()=default;
    LocalSqlite(const LocalSqlite&)=delete;
    LocalSqlite& operator=(const LocalSqlite&)=delete;
    ~LocalSqlite(){if(db)close_db(db);}
};
