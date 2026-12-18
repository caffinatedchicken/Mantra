// SPDX-License-Identifier: GPL-3.0-or-later
#include "metadata_photo.h"
// Private copies of explicitly chosen files. No provider or playback calls.
namespace metadata_archive {
enum { Notes=5421, ImportText, ImportImage, Remove, Status };
struct Entry {
    fs::path directory;
    bool artist=false,has_text=false,has_image=false;
    wstring text,message,image_credit;
    HBITMAP image=nullptr;
    std::atomic<bool> ready{false};
    ~Entry(){if(image)DeleteObject(image);}
    fs::path file(bool jpg) const {
        if(jpg)return directory/(artist?L"artist.jpg":L"cover.jpg");
        return directory/(artist?L"biography.txt":L"album.txt");
    }
};

// Until a provider ID is confirmed, keep identical names on separate servers
// separate. A missing server album ID gets a track-specific entry.
static fs::path directory(const wchar_t *path,bool artist,const wstring &name){
    auto base=catalog_dir();
    if(base.empty() || !path || !*path || (artist && name.empty()))return {};
    NavRef ref;
    wstring scope=L"local";
    string subject=utf8(name);
    if(nav_ref(path,ref)){
        scope=ref.key;
        if(!artist){
            std::lock_guard<std::mutex> guard(quality_lock);
            auto it=track_albums.find({ref.key,ref.id});
            subject=it==track_albums.end()?"track:"+ref.id:"album:"+it->second;
        }
    }else{
        if(!shield_plain_local(path))return {};
        if(!artist)scope=fs::path(path).parent_path().wstring();
    }
    auto key=cache_hash(scope,subject);
    if(!audio_cache::digest(key))return {};
    return base.parent_path()/L"MetadataForge"/(artist?L"Artists":L"Albums")/key;
}

static bool allowed(const LocalStorageAccess &access,const fs::path &path){
    return path.native().size()<MAX_PATH && shield_plain_local(path.c_str()) && access.allows(path);
}
static bool read_file(const fs::path &path,bool jpg,std::vector<BYTE> &bytes){
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION info{};
    bool ok=GetFileInformationByHandle(h,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        !info.nFileSizeHigh && info.nFileSizeLow && info.nFileSizeLow<=(jpg?16*1024*1024:256*1024);
    if(ok){
        try{bytes.resize(info.nFileSizeLow);}catch(...){CloseHandle(h);throw;}
        DWORD n=0;
        ok=ReadFile(h,bytes.data(),info.nFileSizeLow,&n,nullptr) && n==info.nFileSizeLow;
    }
    CloseHandle(h);
    return ok;
}
static bool decode(Entry &e,bool jpg,const std::vector<BYTE> &bytes){
    if(jpg){
        if(bytes.size()<4 || bytes[0]!=0xff || bytes[1]!=0xd8 || bytes[2]!=0xff)return false;
        e.image=cover_bytes(bytes.data(),(unsigned)bytes.size());
        if(e.artist && e.image)e.image_credit=wide(forge_lookup::photo_credit(bytes));
        return e.image!=nullptr;
    }
    auto text=wide(string(bytes.begin(),bytes.end()));
    if(!text.empty() && text[0]==0xfeff)text.erase(0,1);
    if(text.empty())return false;
    for(auto c:text){
        if(c<32 && c!=L'\t' && c!=L'\n' && c!=L'\r')return false;
    }
    wchar_t prev=0;
    for(auto c:text){
        if(c==L'\n' && prev!=L'\r')e.text+=L'\r';
        e.text+=c;prev=c;
    }
    return true;
}
static bool store(const LocalStorageAccess &access,const fs::path &dst,const std::vector<BYTE> &bytes,bool replace=true){
    std::error_code ec;
    fs::create_directories(dst.parent_path(),ec);
    if(ec || !allowed(access,dst))return false;
    auto tmp=dst;
    tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
    if(!allowed(access,tmp))return false;
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    bool ok=WriteFile(h,bytes.data(),(DWORD)bytes.size(),&written,nullptr) && written==bytes.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if(ok && allowed(access,dst) && MoveFileExW(tmp.c_str(),dst.c_str(),(replace?MOVEFILE_REPLACE_EXISTING:0)|MOVEFILE_WRITE_THROUGH))return true;
    if(allowed(access,tmp))DeleteFileW(tmp.c_str());
    return false;
}
static void load(Entry &e,int action,const fs::path &input){
    LocalStorageAccess access;
    if(e.directory.empty() || !allowed(access,e.directory)){
        e.directory.clear();e.message=L"Archive unavailable";return;
    }
    for(bool jpg:{false,true}){
        auto dst=e.file(jpg);
        if(!allowed(access,dst)){e.message=L"Archive path blocked";continue;}
        if(action==Remove && !DeleteFileW(dst.c_str())){
            DWORD err=GetLastError();
            if(err!=ERROR_FILE_NOT_FOUND && err!=ERROR_PATH_NOT_FOUND)e.message=L"Could not remove copy";
        }
        if(action==(jpg?ImportImage:ImportText)){
            std::vector<BYTE> data;
            auto ext=input.extension().wstring();
            bool valid=jpg?(!_wcsicmp(ext.c_str(),L".jpg") || !_wcsicmp(ext.c_str(),L".jpeg")):!_wcsicmp(ext.c_str(),L".txt");
            if(!valid || !allowed(access,input) || !read_file(input,jpg,data) || !decode(e,jpg,data))
                e.message=jpg?L"Choose a valid local JPEG (16 MB max)":L"Choose local UTF-8 text (256 KB max)";
            else if(store(access,dst,data)){
                (jpg?e.has_image:e.has_text)=true;
                e.message=L"Saved offline";continue;
            }else{
                e.message=L"Could not save copy";
                if(jpg){DeleteObject(e.image);e.image=nullptr;}else e.text.clear();
            }
        }
        if(GetFileAttributesW(dst.c_str())==INVALID_FILE_ATTRIBUTES)continue;
        (jpg?e.has_image:e.has_text)=true;
        std::vector<BYTE> data;
        if(!read_file(dst,jpg,data) || !decode(e,jpg,data))e.message=L"Unreadable archive file";
    }
    if(e.message.empty())e.message=e.has_image || e.has_text?L"Saved offline":L"Local copies only";
}
}
