// SPDX-License-Identifier: GPL-3.0-or-later
#include "cache_store.h"

using namespace audio_cache;
static constexpr uint64_t MiB=1024*1024;
static constexpr wchar_t config_key[]=L"Software\\MANTRA\\Phase1";
struct Options{DWORD ram=0,mib=512;fs::path base;};
static std::mutex cache_guard;
static Options options;
static std::once_flag initialized;
static std::map<std::string,std::pair<Entry,std::shared_ptr<Bytes>>> memory_tracks;
static unsigned long long sequence=0,epoch=0;
static fs::path filling_disk;
static bool clear_after_fill=false;
static std::atomic<int> buffered{-1};
extern "C" int cache_percent(){return buffered.load();}
static void init_cache(){
    std::call_once(initialized,[]{
        DWORD size=4;
        RegGetValueW(HKEY_CURRENT_USER,config_key,L"CacheRAM",RRF_RT_REG_DWORD,nullptr,&options.ram,&size);
        size=4;RegGetValueW(HKEY_CURRENT_USER,config_key,L"CacheMiB",RRF_RT_REG_DWORD,nullptr,&options.mib,&size);
        if(!options.mib || options.mib>1048576)options.mib=512;
        wchar_t root[32768]={};size=sizeof(root);
        if(RegGetValueW(HKEY_CURRENT_USER,config_key,L"CacheFolder",RRF_RT_REG_SZ,nullptr,root,&size)==ERROR_SUCCESS && *root)options.base=root;
        else options.base=catalog_dir().parent_path();
    });
}
static fs::path cache_dir(const Options &o){return o.base/L"MANTRA-AudioCache-v1";}
static std::string cache_hash(const wstring &key,const string &id){
    string data=utf8(key)+"/"+id;BYTE bytes[32];
    DWORD n=sizeof(bytes);if(!CryptHashCertificate(0,CALG_SHA_256,0,(BYTE*)data.data(),data.size(),bytes,&n) || n!=32)return {};
    return hex(bytes,sizeof(bytes));
}
static void trim_memory(uint64_t limit,uint64_t incoming){
    std::vector<Entry> rows;
    for(auto &it:memory_tracks)rows.push_back(it.second.first);
    for(auto &album:eviction(rows,limit,incoming))
        for(auto it=memory_tracks.begin();it!=memory_tracks.end();){if(it->second.first.album==album)it=memory_tracks.erase(it);else ++it;}
}
// Serialise changes across portable copies using the same directory.
struct DiskLock{
    std::shared_ptr<LocalStorageAccess> access=std::make_shared<LocalStorageAccess>();
    HANDLE file=INVALID_HANDLE_VALUE;
    explicit DiskLock(const fs::path &dir){
        if(!access->allows(dir))return;
        std::error_code ec;fs::create_directories(dir,ec);if(ec)return;
        auto path=dir/L".mantra-lock";
        if(!access->allows(path))return;
        file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_HIDDEN,nullptr);
    }
    ~DiskLock(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    explicit operator bool()const{return file!=INVALID_HANDLE_VALUE;}
};
static wstring dialog_text(HWND d,int id){
    auto h=GetDlgItem(d,id);wstring s(GetWindowTextLengthW(h)+1,0);
    s.resize(GetWindowTextW(h,s.data(),s.size()));return s;
}
static INT_PTR CALLBACK cache_dialog(HWND d,UINT m,WPARAM w,LPARAM){
    if(m==WM_INITDIALOG){theme_dialog(d);
        init_cache();std::lock_guard<std::mutex> lock(cache_guard);
        for(auto label:{L"512 MB",L"1 GB",L"2 GB",L"5 GB",L"Custom (MB)"})SendDlgItemMessageW(d,2301,CB_ADDSTRING,0,(LPARAM)label);
        DWORD sizes[]={512,1024,2048,5120};int index=0;while(index<4 && sizes[index]!=options.mib)index++;
        SendDlgItemMessageW(d,2301,CB_SETCURSEL,index,0);SetDlgItemInt(d,2302,options.mib,FALSE);
        EnableWindow(GetDlgItem(d,2302),index==4);CheckDlgButton(d,2303,options.ram?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(d,2304,options.base.c_str());return TRUE;
    }
    if(m==WM_CLOSE || (m==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(d,0);return TRUE;}
    if(m!=WM_COMMAND)return FALSE;
    if(LOWORD(w)==2301){EnableWindow(GetDlgItem(d,2302),SendDlgItemMessageW(d,2301,CB_GETCURSEL,0,0)==4);return TRUE;}
    if(LOWORD(w)==2305){
        BROWSEINFOW b{};b.hwndOwner=d;b.lpszTitle=L"Choose a parent folder for the MANTRA audio cache";b.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
        wchar_t path[MAX_PATH];
        if(shield_folder_picker(&b,path,FALSE))SetDlgItemTextW(d,2304,path);return TRUE;
    }
    if(LOWORD(w)==2306){
        std::lock_guard<std::mutex> lock(cache_guard);++epoch;memory_tracks.clear();
        auto dir=cache_dir(options);
        if(filling_disk==dir){clear_after_fill=true;SetDlgItemTextW(d,2307,L"Cache clear queued for the end of the active download.");return TRUE;}
        DiskLock guard(dir);bool ok=guard && trim_disk(dir,0,0);
        SetDlgItemTextW(d,2307,ok?L"Cache cleared. A playing track may remain in use until stopped.":L"RAM cleared. Disk cache busy; stop playback and try again.");return TRUE;
    }
    if(LOWORD(w)==IDOK){
        BOOL valid=TRUE;DWORD sizes[]={512,1024,2048,5120};auto idx=SendDlgItemMessageW(d,2301,CB_GETCURSEL,0,0);
        Options o;o.mib=idx>=0 && idx<4?sizes[idx]:GetDlgItemInt(d,2302,&valid,FALSE);o.ram=IsDlgButtonChecked(d,2303)==BST_CHECKED;
        o.base=dialog_text(d,2304);if(!valid || !o.mib || o.mib>1048576 || !o.base.is_absolute()){
            SetDlgItemTextW(d,2307,L"Enter a positive MB limit (up to 1 TB) and an absolute folder.");return TRUE;
        }
        std::lock_guard<std::mutex> lock(cache_guard);
        if(!o.ram){auto dir=cache_dir(o);DiskLock g(dir);if(!g || !trim_disk(dir,o.mib*MiB,0)){
            SetDlgItemTextW(d,2307,L"Folder unavailable or cache busy. Stop playback and try again.");return TRUE;}}
        if(RegSetKeyValueW(HKEY_CURRENT_USER,config_key,L"CacheMiB",REG_DWORD,&o.mib,4) ||
           RegSetKeyValueW(HKEY_CURRENT_USER,config_key,L"CacheRAM",REG_DWORD,&o.ram,4) ||
           RegSetKeyValueW(HKEY_CURRENT_USER,config_key,L"CacheFolder",REG_SZ,o.base.c_str(),(o.base.native().size()+1)*sizeof(wchar_t))){
            SetDlgItemTextW(d,2307,L"Windows could not save the cache settings.");return TRUE;}
        ++epoch;options=o;trim_memory(o.ram?o.mib*MiB:0,0);EndDialog(d,1);return TRUE;
    }
    return FALSE;
}
extern "C" void cache_settings(HWND owner){DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2300),owner,cache_dialog,0);}
