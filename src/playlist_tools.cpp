// SPDX-License-Identifier: GPL-3.0-or-later
#include "m3u_lines.h"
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
extern "C" bool drop_albums(HWND tree,HTREEITEM item,int (*append)(const wchar_t*)){
    auto group=is_marked(item)?marked:std::vector<HTREEITEM>{item};
    for(auto album:group){
        TVITEMW t{};t.mask=TVIF_PARAM;t.hItem=album;
        if(!TreeView_GetItem(tree,&t) || !t.lParam)return false;
        fs::path folder((const wchar_t*)t.lParam);
        Paths paths;std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
            auto p=it->path();
            if(!_wcsicmp(p.extension().c_str(),L".flac") && it->is_regular_file(ec))paths.push_back(p.native());
        }
        if(ec)return false;
        std::sort(paths.begin(),paths.end(),[](auto &a,auto &b){return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;});
        for(auto &p:paths)if(!append(p.c_str()))return false;
    }
    return true;
}
extern "C" bool write_m3u(const wchar_t *file,int count,const wchar_t* (*path)(int)){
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
extern "C" bool add_m3u(const wchar_t *file,int (*append)(const wchar_t*)){
    std::ifstream in(fs::path(file),std::ios::binary|std::ios::ate);
    if(!in || in.tellg()>16*1024*1024)return false;
    in.seekg(0);Paths files;
    bool valid=read_m3u_lines(in,[&](const std::string &line){
        int len=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.data(),line.size(),nullptr,0);
        if(!len || len>=32768)return false;
        wstring w(len,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.data(),line.size(),w.data(),len);
        auto p=(fs::path(file).parent_path()/w).lexically_normal();
        if(w.find(L"://")!=w.npos || _wcsicmp(p.extension().c_str(),L".flac") || p.native().size()>=32768)return false;
        files.push_back(p.native());return true;
    });
    if(!valid)return false;
    for(auto &p:files)if(!append(p.c_str()))return false;
    return true;
}
extern "C" bool has_marks(){return !marked.empty();}
