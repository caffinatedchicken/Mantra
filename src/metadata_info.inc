// SPDX-License-Identifier: GPL-3.0-or-later
// Included after the catalogue and Rabbit Hole helpers in navidrome.cpp.
#include "edition_tags.h"
#include "now_fields.h"
#include "metadata_archive.inc"
#include "metadata_lookup.inc"

HBITMAP local_album_cover(const wchar_t *,uint64_t,unsigned);

namespace metadata_info {
static wstring label(const wstring &s){
    return copyable_label(s.c_str()) ? s : L"";
}
static wstring known(const wstring &s){return s.empty()?L"Unknown":s;}

struct Album {
    wstring artist,year,genre,quality,source,folder,folder_album;
    bool inferred_artist=false;
    std::vector<wstring> tracks;
    HBITMAP art=nullptr;
    std::atomic<bool> ready{false},cancelled{false};
    ~Album(){if(art)DeleteObject(art);}
};

// Read only already-published catalogue and track data on the UI thread.
// In particular nav_quality(), lookup() and nav_cover() may start requests.
static void cached_album(Album &out,const NavRef &ref,bool mp3){
    out.source=L"Server library";
    string id;
    NavQuality quality{};
    {
        std::lock_guard<std::mutex> guard(quality_lock);
        auto key=std::make_pair(ref.key,ref.id);
        auto album=track_albums.find(key);
        if(album!=track_albums.end())id=album->second;
        auto hint=hints.find(key);
        if(hint!=hints.end()){
            quality=hint->second.audio;
            out.folder=hint->second.folder;
        }
        auto probe=probed.find(key);
        if(probe!=probed.end())quality=probe->second;
    }
    out.quality=rabbit_quality(quality.bits,quality.rate,mp3,quality.kbps);
    if(id.empty())return;
    for(const auto &[root,source]:sources){
        if(source.file.stem().wstring()!=ref.key)continue;
        out.source=source.catalog.ampache?L"Ampache":L"Navidrome";
        for(const auto &a:source.catalog.albums)if(a.id==id){
            out.artist=label(wide(a.artist));
            if(a.year>0)out.year=std::to_wstring(a.year);
            out.genre=label(wide(a.genre));
            break;
        }
        auto found=lookups.find({ref.key,id});
        if(found!=lookups.end() && found->second->done && found->second->ok){
            for(const auto &song:found->second->songs){
                wstring title=track_caption(song.c_str());
                title.resize(caption_length(title.c_str()));
                out.tracks.push_back(known(label(title)));
            }
        }
        break;
    }
}

static void local_album(Album &out,const fs::path &path){
    LocalStorageAccess access;
    if(!shield_plain_local(path.c_str()) || !access.allows(path))return;
    out.source=L"Local";
    auto inferred=folder_hints::parse(path.parent_path().filename().wstring());
    out.folder=inferred.summary();
    out.folder_album=inferred.album;
    EditionTags sample;
    auto f=drflac_open_file_with_metadata_w(path.c_str(),edition_tags,&sample,nullptr);
    if(!f)return;
    unsigned bits=f->bitsPerSample,rate=f->sampleRate;
    drflac_close(f);
    out.quality=rabbit_quality(bits,rate,false);
    const auto &tags=sample.tags;
    out.artist=label(wide(tags.artist));
    if(!*tags.artist && !inferred.artist.empty()){out.inferred_artist=true;out.artist=inferred.artist+L" (folder)";}
    out.year=label(wide(tags.date)).substr(0,4);
    if(out.year.size()!=4 || out.year.find_first_not_of(L"0123456789")!=wstring::npos)out.year.clear();
    out.genre=label(wide(tags.genre));
    if(out.cancelled)return;
    out.art=local_album_cover(path.c_str(),sample.offset,sample.bytes);
    if(!*tags.album)return;

    // A folder may contain several releases. Only list matching tagged FLACs.
    std::vector<std::pair<int,wstring>> rows;
    std::error_code ec;
    for(fs::directory_iterator it(path.parent_path(),ec),end;!ec && it!=end;it.increment(ec)){
        if(out.cancelled)return;
        const auto &p=it->path();
        if(_wcsicmp(p.extension().c_str(),L".flac") || !shield_plain_local(p.c_str()) ||
           !access.allows(p) || !it->is_regular_file(ec))continue;
        AlbumTags track{};
        if(p==path)track=tags;
        else{
            auto file=drflac_open_file_with_metadata_w(p.c_str(),album_tags,&track,nullptr);
            if(!file)continue;
            drflac_close(file);
        }
        if(strcmp(track.album,tags.album) || strcmp(track.artist,tags.artist))continue;
        string number=track.track_number;
        int n=positive_tag(number.substr(0,number.find('/')).c_str());
        wstring title=known(label(wide(track.title)));
        auto credit=label(wide(track.track_artist));
        if(!credit.empty() && credit!=out.artist)title+=L"   /   "+credit;
        rows.emplace_back(n?n:10001,(n?std::to_wstring(n)+L"   ·   ":L"")+title);
    }
    std::sort(rows.begin(),rows.end());
    for(auto &row:rows)out.tracks.push_back(std::move(row.second));
}

struct View {
    HWND window=nullptr;
    std::shared_ptr<rabbit::Snapshot> index;
    bool owns_index=false;
    std::shared_ptr<Album> album;
    wstring artist,track,album_title;
    std::shared_ptr<metadata_archive::Entry> archive;
    void reset(){
        if(owns_index && index)roulette_cancel(index->r);
        owns_index=false;
        index.reset();
        if(album)album->cancelled=true;
        album.reset();
    }
};
static View artist_view,album_view;

static void put(HWND h,int id,const wstring &s){SetDlgItemTextW(h,id,s.c_str());}
static void row(HWND h,const wstring &s){
    SendDlgItemMessageW(h,5403,LB_ADDSTRING,0,(LPARAM)s.c_str());
}
static void finish(View &v){
    HWND h=v.window;
    if(v.index){
        const auto &lib=*v.index;
        int state=lib.done.load();
        if(!state)return;
        KillTimer(h,1);
        if(state<0){put(h,5404,L"Library unavailable");return;}
        auto match=lib.albums.find(rabbit::normal(v.artist));
        if(match==lib.albums.end()){put(h,5404,L"No matching albums in the library");return;}
        for(int i:match->second){
            auto title=label(wide(roulette_title(lib.r,i)));
            if(title.empty())continue;
            auto split=title.find(L" — ");
            if(split!=wstring::npos)title.erase(0,split+3);
            // Never render roulette_path: it can contain a server address.
            if(*roulette_server(lib.r,i))title+=L"   ·   Server";
            else{
                unsigned bits,rate;
                roulette_resolution(lib.r,i,&bits,&rate);
                title+=L"   ·   "+rabbit_quality(bits,rate,false);
            }
            row(h,title);
        }
        auto count=SendDlgItemMessageW(h,5403,LB_GETCOUNT,0,0);
        put(h,5404,std::to_wstring(count)+(count==1?L" edition":L" editions"));
    }else if(v.album && v.album->ready){
        KillTimer(h,1);
        auto &a=*v.album;
        if(v.album_title.empty() && !a.folder_album.empty())put(h,5401,a.folder_album+L" (folder)");
        put(h,5409,a.folder.empty()?L"":L"Folder hints   ·   "+a.folder);
        put(h,5402,L"Album artist   ·   "+known(a.artist));
        put(h,5406,L"Year   ·   "+known(a.year));
        put(h,5407,L"Genre   ·   "+known(a.genre));
        put(h,5408,L"Track audio   ·   "+known(a.quality));
        if(a.tracks.empty())row(h,known(v.track));
        else for(const auto &s:a.tracks)row(h,s);
        put(h,5404,known(a.source)+(a.tracks.empty()?L"   /   Selected track only":
            L"   /   "+std::to_wstring(a.tracks.size())+(a.tracks.size()==1?L" track":L" tracks")));
        InvalidateRect(GetDlgItem(h,5405),nullptr,TRUE);
    }
}
static void archive_controls(HWND h,bool enabled,bool removable){
    EnableWindow(GetDlgItem(h,forge_lookup::Fetch),enabled);
    EnableWindow(GetDlgItem(h,metadata_archive::ImportText),enabled);
    EnableWindow(GetDlgItem(h,metadata_archive::ImportImage),enabled);
    EnableWindow(GetDlgItem(h,metadata_archive::Remove),enabled && removable);
}
static void read_archive(View &v,bool artist,const fs::path &directory,int action=0,fs::path input={}){
    using namespace metadata_archive;
    auto h=v.window;
    auto e=std::make_shared<metadata_archive::Entry>();
    e->artist=artist;e->directory=directory;
    v.archive=e;
    archive_controls(h,false,false);
    put(h,Notes,L"");
    put(h,Status,L"Reading archive…");
    InvalidateRect(GetDlgItem(h,5405),nullptr,TRUE);
    if(!SetTimer(h,2,80,nullptr)){put(h,Status,L"Archive unavailable");return;}
    try{
        std::thread([e,action,input=std::move(input)]{
            HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            try{load(*e,action,input);}catch(...){e->message=L"Archive unavailable";}
            if(SUCCEEDED(com))CoUninitialize();
            e->ready=true;
        }).detach();
    }catch(...){KillTimer(h,2);put(h,Status,L"Archive unavailable");}
}
static void archive_command(View &v,int action){
    using namespace metadata_archive;
    auto e=v.archive;auto h=v.window;
    if(!e || !e->ready || e->directory.empty())return;
    wchar_t file[MAX_PATH]={};
    if(action==Remove){
        if(MessageBoxW(h,L"Remove the saved text and picture from The Archive? Original files are unchanged.",
                       L"Clear offline copies",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    }else{
        bool jpg=action==ImportImage;
        OPENFILENAMEW picker={sizeof(picker)};
        picker.hwndOwner=h;picker.lpstrFile=file;picker.nMaxFile=MAX_PATH;
        picker.lpstrTitle=jpg?L"Import local JPEG":L"Import local UTF-8 text";
        picker.lpstrFilter=jpg?L"JPEG images\0*.jpg;*.jpeg\0\0":L"UTF-8 text\0*.txt\0\0";
        picker.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_DONTADDTORECENT|OFN_NODEREFERENCELINKS;
        if(!shield_file_picker(&picker,FALSE,FALSE) || v.archive!=e)return;
        if((jpg?e->has_image:e->has_text) && MessageBoxW(h,L"Replace this offline copy?",
                    L"The Archive",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    }
    if(v.archive==e)read_archive(v,e->artist,e->directory,action,file);
}
static void draw_cover(DRAWITEMSTRUCT &d,const View &v){
    auto art=v.album && v.album->ready?v.album->art:nullptr;
    if(!art && v.archive && v.archive->ready)art=v.archive->image;
    forge_lookup::draw_art(d,art,&v==&artist_view?L"No portrait":L"No cover");
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(h,DWLP_USER,l);
        theme_dialog(h);
        return TRUE;
    }
    auto v=(View*)GetWindowLongPtrW(h,DWLP_USER);
    if(!v)return FALSE;
    if(msg==WM_DRAWITEM && w==5405){draw_cover(*(DRAWITEMSTRUCT*)l,*v);return TRUE;}
    if(msg==WM_TIMER && w==2){
        using namespace metadata_archive;
        auto e=v->archive;
        if(e && e->ready){
            KillTimer(h,2);
            put(h,Notes,e->image_credit.empty()?e->text:e->text+(e->text.empty()?L"":L"\r\n\r\n")+e->image_credit);
            put(h,Status,e->message);
            archive_controls(h,!e->directory.empty(),e->has_text || e->has_image);
            InvalidateRect(GetDlgItem(h,5405),nullptr,TRUE);
        }
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(w)==forge_lookup::Fetch){
        auto e=v->archive;
        if(!e || !e->ready || e->directory.empty())return TRUE;
        try{
            forge_lookup::Session session{v->archive,e,v->artist,v->album_title};
            if(v->album && v->album->ready && !v->album->inferred_artist && !v->album->artist.empty())
                session.artist=v->album->artist;
            if(forge_lookup::open(h,session) && v->archive==e)read_archive(*v,e->artist,e->directory);
        }catch(...){put(h,metadata_archive::Status,L"Lookup unavailable");}
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(w)>=metadata_archive::ImportText && LOWORD(w)<=metadata_archive::Remove){
        try{archive_command(*v,LOWORD(w));}catch(...){put(h,metadata_archive::Status,L"Archive unavailable");}
        return TRUE;
    }
    if(msg==WM_TIMER && w==1){finish(*v);return TRUE;}
    if(msg==WM_CLOSE || (msg==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))){
        DestroyWindow(h);return TRUE;
    }
    if(msg==WM_DESTROY){
        KillTimer(h,1);KillTimer(h,2);v->archive.reset();v->reset();v->window=nullptr;return TRUE;
    }
    return FALSE;
}
}

// Called off the UI thread. Only the resulting thumbnail crosses into Lyrics.
// Never open a metadata provider or unlock a vault to fill in missing artwork.
HBITMAP lyrics_cover(const wchar_t *path,const wchar_t *album,bool localOnly){
    NavRef ref;
    bool remote=nav_ref(path,ref);
    if(!remote){
        LocalStorageAccess access;
        if(!shield_plain_local(path) || !access.allows(path))return nullptr;
        EditionTags sample;
        if(auto f=drflac_open_file_with_metadata_w(path,edition_tags,&sample,nullptr))drflac_close(f);
        if(auto art=local_album_cover(path,sample.offset,sample.bytes))return art;
    }
    {
        metadata_archive::Entry copy;
        copy.directory=metadata_archive::directory(path,false,metadata_info::label(album));
        if(!copy.directory.empty()){
            LocalStorageAccess access;
            auto file=copy.file(true);
            std::vector<BYTE> bytes;
            if(metadata_archive::allowed(access,file) && metadata_archive::read_file(file,true,bytes) &&
               metadata_archive::decode(copy,true,bytes)){
                auto image=copy.image;copy.image=nullptr;return image;
            }
        }
    }
    return remote && !localOnly?nav_track_cover(path):nullptr;
}

extern "C" bool metadata_open(HWND owner,bool artist,const wchar_t *path,const wchar_t *credit,
                              const wchar_t *album,const wchar_t *title){
    using namespace metadata_info;
    auto &v=artist?artist_view:album_view;
    try{
        if(!v.window)v.window=CreateDialogParamW(GetModuleHandleW(nullptr),
            MAKEINTRESOURCEW(artist?5400:5410),owner,metadata_info::dialog,(LPARAM)&v);
        HWND h=v.window;
        if(!h)return false;
        KillTimer(h,1);
        SendDlgItemMessageW(h,5403,LB_RESETCONTENT,0,0);
        v.artist=label(credit);v.track=label(title);
        v.album_title=label(album);
        put(h,5401,artist?v.artist:known(v.album_title));
        if(artist){
            put(h,5402,L"Selected track   ·   "+known(v.track));
            put(h,5404,L"Reading library…");
            if(!v.index || v.index->done<0){
                v.reset();
                if(rabbit::library && rabbit::library->done==1)v.index=rabbit::library;
                else{
                    v.index=std::make_shared<rabbit::Snapshot>();
                    v.owns_index=true;
                    roulette_local_only(v.index->r);
                    std::thread(rabbit::index_library,v.index).detach();
                }
            }
        }else{
            v.reset();
            for(int id:{5402,5406,5407,5408,5409})put(h,id,L"");
            put(h,5404,L"Reading album…");
            InvalidateRect(GetDlgItem(h,5405),nullptr,TRUE);
            v.album=std::make_shared<Album>();
            NavRef ref;
            if(nav_ref(path,ref)){
                cached_album(*v.album,ref,mp3_path(path));
                v.album->ready=true;
            }else{
                std::thread([data=v.album,file=fs::path(path)]{
                    try{local_album(*data,file);}catch(...){}
                    data->ready=true;
                }).detach();
            }
        }
        read_archive(v,artist,metadata_archive::directory(path,artist,artist?v.artist:v.album_title));
        if(!SetTimer(h,1,100,nullptr)){DestroyWindow(h);return false;}
        finish(v);
        ShowWindow(h,IsIconic(h)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(h);
        return true;
    }catch(...){
        if(v.window)DestroyWindow(v.window);
        return false;
    }
}
extern "C" int metadata_key(MSG *msg){
    for(auto window:{metadata_info::artist_view.window,metadata_info::album_view.window})
        if(window && IsDialogMessageW(window,msg))return 1;
    return 0;
}
