// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
namespace audio_cache {
namespace fs=std::filesystem;
using Bytes=std::vector<unsigned char>;
struct Entry{std::string album,id;uint64_t size,age;bool mp3=false;};
inline bool digest(const std::string &s){
    return s.size()==64 && s.find_first_not_of("0123456789abcdef")==s.npos;
}
inline std::vector<std::string> eviction(const std::vector<Entry>& rows,uint64_t limit,uint64_t incoming){
    std::map<std::string,std::pair<uint64_t,uint64_t>> albums;
    uint64_t total=0;
    for(auto &e:rows){auto &a=albums[e.album];a.first=std::max(a.first,e.age);a.second+=e.size;total+=e.size;}
    std::vector<std::string> order;for(auto &a:albums)order.push_back(a.first);
    std::sort(order.begin(),order.end(),[&](auto &a,auto &b){return albums[a].first<albums[b].first;});
    size_t n=0;while(n<order.size() && (incoming>limit || total>limit-incoming)){total-=albums[order[n++]].second;}
    order.resize(n);return order;
}
inline std::vector<Entry> disk_rows(const fs::path &dir,std::error_code &ec){
    std::vector<Entry> rows;
    for(fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)){
        auto p=it->path();auto w=p.filename().wstring();
        bool mp3=w.size()==133 && w.substr(129)==L".mp3";
        if((!mp3 && (w.size()!=134 || w.substr(129)!=L".flac")) || w[64]!=L'-')continue;
        if(w.find_first_not_of(L"0123456789abcdef-",0)<129)continue;
        std::string a(w.begin(),w.begin()+64),id(w.begin()+65,w.begin()+129);
        if(!digest(a)||!digest(id)||!fs::is_regular_file(it->symlink_status(ec)))continue;
        auto size=it->file_size(ec);if(ec)break;
        auto t=it->last_write_time(ec);if(ec)break;
        rows.push_back({a,id,size,uint64_t(t.time_since_epoch().count())^(uint64_t(1)<<63),mp3});
    }
    return rows;
}
inline fs::path filename(const fs::path &dir,const Entry &e){return dir/(e.album+"-"+e.id+(e.mp3?".mp3":".flac"));}
inline bool trim_disk(const fs::path &dir,uint64_t limit,uint64_t incoming){
    std::error_code ec;auto rows=disk_rows(dir,ec);if(ec || incoming>limit)return false;
    for(auto &album:eviction(rows,limit,incoming))for(auto &e:rows)if(e.album==album){
        fs::remove(filename(dir,e),ec);if(ec)return false;
    }
    return true;
}
}
