// SPDX-License-Identifier: GPL-3.0-or-later
namespace fs=std::filesystem;
struct Source{fs::path file;NavCatalog catalog;};
static std::map<HTREEITEM,Source> sources;
static std::map<HTREEITEM,std::pair<HTREEITEM,size_t>> ranges;
static HWND library_tree;
static std::map<HTREEITEM,std::pair<wstring,string>> leaves;
static fs::path catalog_dir(){
    wchar_t home[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,home)))return {};
    return fs::path(home)/L"MANTRA"/L"Navidrome";
}
static wstring wide(const string &s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),s.size(),nullptr,0);
    wstring out(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),s.size(),out.data(),n);
    return out;
}
static HTREEITEM node(HTREEITEM parent,const wstring &name,bool children){
    TVINSERTSTRUCTW t{};t.hParent=parent;t.hInsertAfter=TVI_LAST;
    t.item.mask=TVIF_TEXT|TVIF_CHILDREN;t.item.cChildren=children;t.item.pszText=(wchar_t*)name.c_str();
    return (HTREEITEM)SendMessageW(library_tree,TVM_INSERTITEMW,0,(LPARAM)&t);
}
static constexpr size_t batch=250;
extern "C" bool nav_expand(HTREEITEM item){
    if(!library_tree || TreeView_GetChild(library_tree,item))return false;
    auto root=sources.find(item);size_t start=0;
    if(root==sources.end()){
        auto range=ranges.find(item);if(range==ranges.end())return false;
        root=sources.find(range->second.first);start=range->second.second;
    }else if(root->second.catalog.albums.size()>batch){
        auto &albums=root->second.catalog.albums;
        for(size_t i=0;i<albums.size();i+=batch){
            auto h=node(item,std::to_wstring(i+1)+L" – "+std::to_wstring(std::min(i+batch,albums.size()))+L"   "+wide(albums[i].title),true);
            if(h)ranges[h]={item,i};
        }
        return true;
    }
    auto &list=root->second.catalog.albums;
    for(size_t i=start;i<std::min(start+batch,list.size());i++){
        auto leaf=node(item,wide(list[i].title),false);
        if(leaf)leaves[leaf]={root->second.file.stem().wstring(),list[i].id};
    }
    return true;
}
static void mount(Source source){
    auto label=L"Navidrome · "+wide(source.catalog.url)+L" · "+wide(source.catalog.user)+L" ("+std::to_wstring(source.catalog.albums.size())+L")";
    auto h=node(TVI_ROOT,label,!source.catalog.albums.empty());
    if(h)sources.emplace(h,std::move(source));
}
extern "C" void nav_load(HWND tree){
    library_tree=tree;std::error_code ec;auto dir=catalog_dir();if(dir.empty())return;
    for(fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)){
        auto p=it->path();if(p.extension()!=L".catalog" || it->file_size(ec)>64*1024*1024)continue;
        std::ifstream f(p,std::ios::binary);NavCatalog c;
        if(read_catalog(f,c))mount({p,std::move(c)});
    }
}
static void unmount(HTREEITEM h){
    auto key=sources.at(h).file.stem().wstring();
    for(auto it=leaves.begin();it!=leaves.end();)if(it->second.first==key)it=leaves.erase(it);else ++it;
    TreeView_DeleteItem(library_tree,h);
    for(auto it=ranges.begin();it!=ranges.end();){
        if(it->second.first==h)it=ranges.erase(it);else ++it;
    }
    sources.erase(h);
}
extern "C" bool nav_remove(HTREEITEM h){
    auto it=sources.find(h);if(it==sources.end())return false;
    std::error_code ec;fs::remove(it->second.file,ec);if(ec)return false;
    CredDeleteW((L"MANTRA/Navidrome/"+it->second.file.stem().wstring()).c_str(),CRED_TYPE_GENERIC,0);
    unmount(h);return true;
}
static bool save_source(const Query &q){
    auto dir=catalog_dir();if(dir.empty())return false;
    std::error_code ec;fs::create_directories(dir,ec);if(ec)return false;
    HTREEITEM old=nullptr;fs::path file;NavCatalog c{utf8(q.url),utf8(q.user),q.albums};
    while(c.url.size()>8 && c.url.back()=='/')c.url.pop_back();
    for(auto &[h,s]:sources)if(s.catalog.url==c.url && s.catalog.user==c.user){old=h;file=s.file;break;}
    GUID id;wchar_t guid[40];
    if(FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,guid,40))return false;
    auto temp=dir/(wstring(guid)+L".tmp");if(file.empty())file=dir/(wstring(guid)+L".catalog");
    std::ofstream f(temp,std::ios::binary);write_catalog(f,c);
    auto size=f.tellp();f.close();
    if(!f || size>64*1024*1024 || !MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());return false;
    }
    if(!store_login(q,file.stem().wstring()))return false;
    auto key=file.stem().wstring();RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\Phase1",L"LastNavSource",REG_SZ,key.c_str(),(DWORD)((key.size()+1)*sizeof(wchar_t)));
    if(old)unmount(old);mount({file,std::move(c)});return true;
}
