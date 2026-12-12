// SPDX-License-Identifier: GPL-3.0-or-later
#include "m3u_lines.h"
#include "nav_ref.h"
#include "shield_storage.h"
#include <deque>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <windows.h>
#include <commctrl.h>
#include <wchar.h>
namespace fs=std::filesystem;
using std::wstring;
using Paths=std::vector<wstring>;
static std::vector<HTREEITEM> marked;
static void bold(HWND tree,HTREEITEM item,bool on){
    TVITEMW t{};t.mask=TVIF_HANDLE|TVIF_STATE;t.hItem=item;
    t.stateMask=TVIS_BOLD;t.state=on?TVIS_BOLD:0;TreeView_SetItem(tree,&t);
}
extern "C" void forget_mark(HTREEITEM item){
    marked.erase(std::remove(marked.begin(),marked.end(),item),marked.end());
}
extern "C" void clear_marks(HWND tree){
    for(auto item:marked)bold(tree,item,false);
    marked.clear();
}
extern "C" bool is_marked(HTREEITEM item){
    return std::find(marked.begin(),marked.end(),item)!=marked.end();
}
extern "C" void toggle_mark(HWND tree,HTREEITEM item){
    if(!item)return;
    bool add=!is_marked(item);
    if(add)marked.push_back(item);else forget_mark(item);
    bold(tree,item,add);
}
extern bool nav_prepare(HTREEITEM album,std::wstring &key,std::string &id);
extern int nav_paths(const std::wstring &key,const std::string &id,Paths &out);
struct AlbumDrop{wstring key;std::string id;Paths files;};
static std::deque<std::vector<AlbumDrop>> drops;
extern "C" void cancel_drops(){drops.clear();}
extern "C" int finish_drop(int (*append)(const wchar_t*)){
    if(drops.empty())return 0;
    for(auto &album:drops.front()){
        if(album.key.empty())continue;
        int ready=nav_paths(album.key,album.id,album.files);
        if(!ready)return 0;
        if(ready<0){drops.pop_front();return -1;}
        album.key.clear();
    }
    auto group=std::move(drops.front());drops.pop_front();
    for(auto &album:group)for(auto &p:album.files)if(!append(p.c_str()))return -1;
    return 1;
}
static bool album_files(const fs::path &folder,HWND owner,bool prompt,Paths &paths){
    LocalStorageAccess access;
    if(access.status!=ERROR_SUCCESS)return false;
    if(!access.allows(folder)){
        struct Listing {
            uintptr_t handle=0;
            ~Listing(){if(handle)ShieldClose(handle);}
        } list;
        if(open_share(folder.c_str(),owner,1,prompt,&list.handle))return false;
        wchar_t name[MAX_PATH];int directory=0,rc;
        while((rc=ShieldNext(list.handle,name,MAX_PATH,&directory))>0){
            fs::path leaf(name);
            if(!directory && leaf==leaf.filename() && !_wcsicmp(leaf.extension().c_str(),L".flac"))
                paths.push_back((folder/leaf).native());
        }
        if(rc<0)return false;
    }else{
        std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
            auto p=it->path();
            if(!_wcsicmp(p.extension().c_str(),L".flac") && access.allows(p) && it->is_regular_file(ec))
                paths.push_back(p.native());
        }
        if(ec)return false;
    }
    std::sort(paths.begin(),paths.end(),[](auto &a,auto &b){return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;});
    return true;
}
extern "C" int verify_album_files(const wchar_t *folder,const wchar_t *name){
    Paths paths;
    return album_files(folder,nullptr,false,paths) &&
        std::find(paths.begin(),paths.end(),(fs::path(folder)/name).native())!=paths.end()?0:1;
}
extern "C" bool drop_albums(HWND tree,HTREEITEM item,int (*append)(const wchar_t*)){
    auto group=is_marked(item)?marked:std::vector<HTREEITEM>{item};
    std::vector<AlbumDrop> plan;
    for(auto album:group){
        plan.emplace_back();auto &entry=plan.back();
        if(nav_prepare(album,entry.key,entry.id))continue;
        TVITEMW t{};t.mask=TVIF_PARAM;t.hItem=album;
        if(!TreeView_GetItem(tree,&t) || !t.lParam)return false;
        if(!album_files((const wchar_t*)t.lParam,tree,true,entry.files))return false;
    }
    drops.push_back(std::move(plan));
    return true;
}
template<class PathAt> static bool write_playlist(const wchar_t *file,int count,PathAt path){
    LocalStorageAccess access;if(!access.allows(file))return false;
    wchar_t tmp[MAX_PATH];
    if(!GetTempFileNameW(fs::path(file).parent_path().c_str(),L"m3u",0,tmp))return false;
    std::ofstream out(fs::path(tmp),std::ios::binary|std::ios::trunc);
    out<<"#EXTM3U\r\n";
    for(int i=0;i<count && out;i++){
        auto p=path(i);if(!p){out.setstate(std::ios::failbit);break;}
        out<<fs::path(p).u8string()<<"\r\n";
    }
    out.close();
    if(out && MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(tmp);return false;
}
extern "C" bool write_m3u(const wchar_t *file,int count,const wchar_t* (*path)(int)){
    return write_playlist(file,count,path);
}
extern "C" bool write_mix_m3u(const wchar_t *file,int count,const wchar_t* const* paths){
    return write_playlist(file,count,[&](int i){return paths[i];});
}
extern "C" bool add_m3u(const wchar_t *file,int (*append)(const wchar_t*)){
    LocalStorageAccess access;if(!access.allows(file))return false;
    std::ifstream in(fs::path(file),std::ios::binary|std::ios::ate);
    if(!in || in.tellg()>16*1024*1024)return false;
    in.seekg(0);Paths files;
    bool valid=read_m3u_lines(in,[&](const std::string &line){
        int len=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.data(),line.size(),nullptr,0);
        if(!len || len>=32768)return false;
        wstring w(len,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.data(),line.size(),w.data(),len);
        NavRef ref;if(nav_ref(w,ref)){files.push_back(w);return true;}
        auto p=(fs::path(file).parent_path()/w).lexically_normal();
        if(w.find(L"://")!=w.npos || (_wcsicmp(p.extension().c_str(),L".flac") && _wcsicmp(p.extension().c_str(),L".mp3")) || p.native().size()>=32768)return false;
        files.push_back(p.native());return true;
    });
    if(!valid)return false;
    for(auto &p:files)if(!append(p.c_str()))return false;
    return true;
}
extern "C" bool has_marks(){return !marked.empty();}
