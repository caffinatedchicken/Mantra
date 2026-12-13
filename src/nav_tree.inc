// SPDX-License-Identifier: GPL-3.0-or-later
#include "nav_search.h"
namespace fs=std::filesystem;
struct Source{fs::path file;NavCatalog catalog;size_t cursor=0;bool populating=false;HTREEITEM tail=nullptr,hint=nullptr;};
static std::map<HTREEITEM,Source> sources;
static std::vector<wstring> filter_terms;
static HWND library_tree;
static std::map<HTREEITEM,std::pair<wstring,string>> leaves;
static fs::path catalog_dir(){
    wchar_t home[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA|CSIDL_FLAG_DONT_VERIFY,nullptr,0,home)))return {};
    return fs::path(home)/L"MANTRA"/L"Navidrome";
}
static wstring wide(const string &s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),s.size(),nullptr,0);
    wstring out(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),s.size(),out.data(),n);
    return out;
}
static HTREEITEM node(HTREEITEM parent,const wstring &name,bool children,HTREEITEM after=TVI_LAST){
    TVINSERTSTRUCTW t{};t.hParent=parent;t.hInsertAfter=after;
    t.item.mask=TVIF_TEXT|TVIF_CHILDREN;t.item.cChildren=children;t.item.pszText=(wchar_t*)name.c_str();
    return (HTREEITEM)SendMessageW(library_tree,TVM_INSERTITEMW,0,(LPARAM)&t);
}
static bool contains_word(const wstring &label,const wstring &word){
    return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,
        label.c_str(),(int)label.size(),word.c_str(),(int)word.size(),nullptr,nullptr,nullptr,0)>=0;
}
static wstring reveal_key;
static string reveal_id;
static void populate(HTREEITEM root,Source &s){
    auto started=GetTickCount64();unsigned added=0;size_t begin=s.cursor;
    auto key=s.file.stem().wstring();
    for(;s.cursor<s.catalog.albums.size();++s.cursor){
        if(added>=512 || (s.cursor!=begin && s.cursor%32==0 && GetTickCount64()-started>=8))break;
        auto &album=s.catalog.albums[s.cursor];auto label=wide(album.title);
        if(!matches_album(label,filter_terms,contains_word))continue;
        auto h=node(root,label,false,s.tail?s.tail:TVI_FIRST);
        if(h){leaves[h]={key,album.id};s.tail=h;++added;
            if(reveal_key==key && reveal_id==album.id){
                reveal_key.clear();reveal_id.clear();TreeView_SelectItem(library_tree,h);TreeView_EnsureVisible(library_tree,h);
            }
            if(s.hint){TreeView_DeleteItem(library_tree,s.hint);s.hint=nullptr;}
        }
    }
    s.populating=s.cursor<s.catalog.albums.size();
    if(!s.tail && !filter_terms.empty()){
        auto label=s.populating?L"Searching…":L"No matching albums";
        if(!s.hint)s.hint=node(root,label,false);
        else if(!s.populating){TVITEMW t{};t.hItem=s.hint;t.mask=TVIF_TEXT;t.pszText=(wchar_t*)label;TreeView_SetItem(library_tree,&t);}
    }
}
extern "C" bool nav_expand(HTREEITEM item){
    auto it=sources.find(item);if(it==sources.end())return false;
    auto &s=it->second;
    if(!s.cursor && !s.tail)populate(item,s);
    return true;
}
extern "C" void nav_fill_tick(){
    for(auto &[root,s]:sources)if(s.populating){populate(root,s);break;}
}
extern "C" void nav_search(const wchar_t *text){
    auto next=search_terms(text);if(next==filter_terms)return;
    reveal_key.clear();reveal_id.clear();filter_terms=std::move(next);
    SendMessageW(library_tree,WM_SETREDRAW,FALSE,0);
    for(auto &[root,s]:sources){
        bool expanded=TreeView_GetItemState(library_tree,root,TVIS_EXPANDED)&TVIS_EXPANDED;
        while(auto child=TreeView_GetChild(library_tree,root)){
            leaves.erase(child);TreeView_DeleteItem(library_tree,child);
        }
        s.cursor=0;s.tail=s.hint=nullptr;s.populating=false;
        TVITEMW t{};t.mask=TVIF_CHILDREN;t.hItem=root;t.cChildren=!s.catalog.albums.empty();TreeView_SetItem(library_tree,&t);
        if(expanded || !filter_terms.empty()){
            nav_expand(root);TreeView_Expand(library_tree,root,TVE_EXPAND);
        }
    }
    SendMessageW(library_tree,WM_SETREDRAW,TRUE,0);
    RedrawWindow(library_tree,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE);
}
static void mount(Source source){
    auto label=(source.catalog.ampache?L"Ampache · ":L"Navidrome · ")+wide(source.catalog.url)+L" · "+wide(source.catalog.user)+L" ("+std::to_wstring(source.catalog.albums.size())+L")";
    auto h=node(TVI_ROOT,label,!source.catalog.albums.empty());
    if(h){
        auto key=source.file.stem().wstring();
        if(nav_key(key)){
            std::lock_guard<std::mutex> guard(vault_accounts_lock);
            vault_accounts[key]=music_account(key,source.catalog.ampache,wide(source.catalog.user),wide(source.catalog.url));
        }
        sources.emplace(h,std::move(source));if(!filter_terms.empty())TreeView_Expand(library_tree,h,TVE_EXPAND);}
}
extern "C" void nav_load(HWND tree){
    library_tree=tree;std::error_code ec;LocalStorageAccess access;auto dir=catalog_dir();if(!access.allows(dir))return;
    for(fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)){
        auto p=it->path();if(p.extension()!=L".catalog" || !access.allows(p) || it->file_size(ec)>64*1024*1024)continue;
        std::ifstream f(p,std::ios::binary);NavCatalog c;
        if(read_catalog(f,c))mount({p,std::move(c)});
    }
}
static void unmount(HTREEITEM h){
    auto key=sources.at(h).file.stem().wstring();
    for(auto it=leaves.begin();it!=leaves.end();)if(it->second.first==key)it=leaves.erase(it);else ++it;
    TreeView_DeleteItem(library_tree,h);
    sources.erase(h);
    std::lock_guard<std::mutex> guard(vault_accounts_lock);vault_accounts.erase(key);
}
extern "C" bool nav_remove(HTREEITEM h){
    auto it=sources.find(h);if(it==sources.end())return false;
    LocalStorageAccess access;if(!access.allows(it->second.file))return false;
    std::error_code ec;fs::remove(it->second.file,ec);if(ec)return false;
    if(EggVault(EGG_STATE,nullptr)==EGG_NONE)CredDeleteW((L"MANTRA/Navidrome/"+it->second.file.stem().wstring()).c_str(),CRED_TYPE_GENERIC,0);
    unmount(h);return true;
}
static bool save_source(const Query &q){
    LocalStorageAccess access;auto dir=catalog_dir();if(!access.allows(dir))return false;
    std::error_code ec;fs::create_directories(dir,ec);if(ec)return false;
    HTREEITEM old=nullptr;fs::path file;NavCatalog c{utf8(q.url),utf8(q.user),q.albums,q.ampache};
    while(c.url.size()>8 && c.url.back()=='/')c.url.pop_back();
    for(auto &[h,s]:sources)if(s.catalog.ampache==c.ampache && s.catalog.url==c.url && s.catalog.user==c.user){old=h;file=s.file;break;}
    GUID id;wchar_t guid[40];
    if(FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,guid,40))return false;
    auto temp=dir/(wstring(guid)+L".tmp");if(file.empty())file=dir/(wstring(guid)+L".catalog");
    if(!access.allows(temp) || !access.allows(file))return false;
    std::ofstream f(temp,std::ios::binary);write_catalog(f,c);
    auto size=f.tellp();f.close();
    if(!f || size>64*1024*1024 || !MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());return false;
    }
    if(!q.vaulted && !store_login(q,file.stem().wstring()))return false;
    auto key=file.stem().wstring();RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\Phase1",q.ampache?L"LastAmpacheSource":L"LastNavSource",REG_SZ,key.c_str(),(DWORD)((key.size()+1)*sizeof(wchar_t)));
    if(old)unmount(old);mount({file,std::move(c)});return true;
}

// Select an edition by its server key and album ID, including albums not yet expanded.
extern "C" bool rabbit_reveal_remote(const wchar_t *key,const char *id){
    reveal_key.clear();reveal_id.clear();
    for(auto &[root,s]:sources){
        if(s.file.stem().wstring()!=key)continue;
        auto it=std::find_if(s.catalog.albums.begin(),s.catalog.albums.end(),[&](const auto &a){return a.id==id;});
        if(it==s.catalog.albums.end())return false;
        auto title=wide(it->title);
        nav_search(title.c_str());
        nav_expand(root);TreeView_Expand(library_tree,root,TVE_EXPAND);
        for(auto &[h,ref]:leaves)if(ref.first==key && ref.second==id){
            TreeView_SelectItem(library_tree,h);TreeView_EnsureVisible(library_tree,h);return true;
        }
        // Incremental population will select this exact edition when it reaches it.
        reveal_key=key;reveal_id=id;return true;
    }
    return false;
}
