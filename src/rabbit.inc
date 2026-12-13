// SPDX-License-Identifier: GPL-3.0-or-later
#include <thread>
#include "roulette.h"
#include "rabbit_library.h"
#include "rabbit_quality.h"
extern "C" Roulette *rabbit_library();
extern "C" int rabbit_reveal(const Roulette*,int,const wchar_t*);
namespace rabbit {
enum {Artist=2601,Explore,Back,Similar,Follow,Albums,Open,Key,Save,Status};
static HWND dialog;
static bool use_lastfm;
static const wchar_t provider_key[]=L"Software\\MANTRA\\Discovery";
static wstring player_artist;
static HICON nav_icon,amp_icon;
static const wchar_t target[]=L"MANTRA/Last.fm/Discovery";
struct Snapshot{
    Roulette *r=rabbit_library();
    std::map<wstring,std::vector<int>> albums;
    std::atomic<int> done{0};
    ~Snapshot(){roulette_free(r);}
};
struct Result{
    bool singles=false;
    std::vector<wstring> names;
    wstring message;
    std::atomic<bool> done{false};
};
static std::shared_ptr<Snapshot> library;
static std::shared_ptr<Result> result;
static std::vector<wstring> trail;
static bool rendered;
static std::map<wstring,std::shared_ptr<Result>> visited;
static wstring normal(wstring s){
    auto start=s.find_first_not_of(L" \r\n\t");if(start==wstring::npos)return {};
    s=s.substr(start,s.find_last_not_of(L" \r\n\t")-start+1);
    CharLowerBuffW(s.data(),(DWORD)s.size());return s;
}
static void index_library(std::shared_ptr<Snapshot> lib){
    try{
        if(!lib->r || roulette_scan(lib->r,nullptr)!=1){lib->done=-1;return;}
        for(int i=0;i<roulette_count(lib->r);i++){
            index_rabbit_album(lib->albums,wide(roulette_title(lib->r,i)),i,normal);
        }
        lib->done=1;
    }catch(...){lib->done=-1;}
}
static bool valid_key(const wstring &s){return s.size()==32 && s.find_first_not_of(L"0123456789abcdefABCDEF")==wstring::npos;}
static wstring saved_key(){
    if(EggVault(EGG_STATE,nullptr)!=EGG_NONE){
        wstring key;int rc=vault_login(last_account,key);
        if(rc<0)return {};
        if(rc>0)return key;
    }
    CREDENTIALW *c=nullptr;if(!CredReadW(target,CRED_TYPE_GENERIC,0,&c))return {};
    wstring value;
    if(c->CredentialBlobSize==64)value.assign((const wchar_t*)c->CredentialBlob,32);
    SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);CredFree(c);return value;
}
static bool save_key(wstring &s){
    if(!valid_key(s))return false;
    if(EggVault(EGG_STATE,nullptr)!=EGG_NONE)return vault_store(last_account,s);
    CREDENTIALW c{};c.Type=CRED_TYPE_GENERIC;c.TargetName=(wchar_t*)target;
    c.Persist=CRED_PERSIST_LOCAL_MACHINE;c.CredentialBlob=(BYTE*)s.data();c.CredentialBlobSize=64;
    return CredWriteW(&c,0)!=FALSE;
}
static bool parse_names(const std::vector<BYTE> &bytes,Result &out,bool top){
    if(bytes.empty())return false;
    IStream *stream=SHCreateMemStream(bytes.data(),(UINT)bytes.size());if(!stream)return false;
    IXmlReader *xml=nullptr;bool ok=false,inside=false,name=false;
    HRESULT hr=CreateXmlReader(__uuidof(IXmlReader),(void**)&xml,nullptr);
    if(SUCCEEDED(hr)){
        xml->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit);
        hr=xml->SetInput(stream);XmlNodeType type;
        while(SUCCEEDED(hr) && (hr=xml->Read(&type))==S_OK){
            UINT depth=0;xml->GetDepth(&depth);
            if(type==XmlNodeType_Element){
                const wchar_t *n=nullptr;xml->GetLocalName(&n,nullptr);if(!n)continue;
                if(depth==0)ok=!wcscmp(n,L"lfm") && attribute(xml,L"status")==L"ok";
                if(depth==1)inside=!wcscmp(n,top?L"toptracks":L"similarartists");
                name=inside && depth==3 && !wcscmp(n,L"name");
            }else if(name && (type==XmlNodeType_Text || type==XmlNodeType_CDATA)){
                const wchar_t *v=nullptr;UINT len=0;xml->GetValue(&v,&len);
                if(v && len && len<=512 && out.names.size()<(top?100u:20u))out.names.emplace_back(v,len);
            }else if(type==XmlNodeType_EndElement)name=false;
        }
        xml->Release();
    }
    stream->Release();return ok && hr==S_FALSE;
}
#include "brainz.inc"
static void lookup(const wstring &artist,const wstring &key,Result &out,bool top=false){
    Request r;
    if(!valid_key(key) || EggVault(EGG_STATE,nullptr)==EGG_LOCKED)return;
    string form=top?"method=artist.gettoptracks&limit=100":"method=artist.getsimilar&limit=12";
    form+="&autocorrect=1&artist="+encoded(utf8(artist))+"&api_key=";
    for(wchar_t digit:key)form.push_back((char)digit);
    bool opened=r.open(L"ws.audioscrobbler.com",443,L"/2.0/",&form);
    SecureZeroMemory(form.data(),form.size());
    if(!opened)return;
    auto status=r.status;
    if(status==403){out.message=L"Last.fm denied access (403). Check Pro/key status or select ListenBrainz.";return;}
    if(status!=200){out.message=L"Last.fm returned HTTP "+std::to_wstring(status)+L". Check the key or try again later.";return;}
    BYTE chunk[8192];DWORD count;
    std::vector<BYTE> bytes;
    do{
        if(!r.read(chunk,sizeof(chunk),&count) || bytes.size()+count>512*1024)return;
        bytes.insert(bytes.end(),chunk,chunk+count);
    }while(count);
    if(parse_names(bytes,out,top)){
        if(EggVault(EGG_STATE,nullptr)==EGG_OPEN)vault_used(last_account);
        out.message=out.names.empty()?L"No similar artists found.":L"Select an artist to see its albums, or double-click to follow.";
    }
}
static void request(wstring artist){
    rendered=false;
    auto cached=visited.find(normal(artist));
    if(cached!=visited.end()){result=cached->second;return;}
    auto next=std::make_shared<Result>();result=next;
    bool last=use_lastfm;auto key=last?saved_key():wstring{};
    if(last && !valid_key(key)){next->message=L"Add your Last.fm API key below to look up similar artists.";next->done=true;return;}
    try{std::thread([next,artist,last,key=std::move(key)]() mutable{
        HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        try{next->message=L"Lookup failed. Check your connection and Last.fm key.";if(last)lookup(artist,key,*next);else brainz_lookup(artist,*next,false);}catch(...){}
        SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
        if(SUCCEEDED(com))CoUninitialize();next->done=true;
    }).detach();}catch(...){next->message=L"Could not start lookup.";next->done=true;}
}
static wstring selected_artist(){
    auto i=SendDlgItemMessageW(dialog,Similar,LB_GETCURSEL,0,0);
    if(result && result->done && i>=0 && (size_t)i<result->names.size())return result->names[i];
    return trail.empty()?L"":trail.back();
}
struct EditionQuality{
    wstring label;
    std::atomic<bool> done{false};
};
static std::map<int,wstring> qualities;
static std::shared_ptr<EditionQuality> pending_quality;
static int pending_edition;
static size_t quality_cursor;
static std::vector<int> shown_editions;

static void read_quality(std::shared_ptr<EditionQuality> result,wstring key,string album){
    HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    result->label=L"Unknown";
    try{
        Query q;q.key=key;q.album_id=album;
        if(load_login(q))fetch(q);
        if(q.ok && !q.songs.empty()){
            auto meta=q.qualities.front();
            bool mp3=mp3_path(q.songs.front().c_str());
            if(!mp3 && (!meta.bits || !meta.rate)){
                NavRef ref;
                if(nav_ref(q.songs.front().c_str(),ref)){
                    q.album_id.clear();q.cover_id.clear();q.song_id=ref.id;
                    Request r;unsigned char header[42];DWORD used=0;
                    if(open_request(q,r)){
                        while(used<sizeof(header)){
                            DWORD n=0;
                            if(!r.read(header+used,sizeof(header)-used,&n) || !n)break;
                            used+=n;
                        }
                        size_t pos=0;string medium;
                        probe_flac([&](unsigned char *dst,size_t n){
                            if(n>used-pos)return false;
                            memcpy(dst,header+pos,n);pos+=n;return true;
                        },meta,medium);
                    }
                }
            }
            result->label=rabbit_quality(meta.bits,meta.rate,mp3,meta.kbps);
        }
    }catch(...){}
    if(SUCCEEDED(com))CoUninitialize();
    result->done=true;
}
static wstring edition_title(int i){
    auto title=wide(roulette_title(library->r,i));
    auto split=title.find(L" — ");
    if(split!=wstring::npos)title.erase(0,split+3);
    return title;
}
static wstring edition_quality(int i){
    auto it=qualities.find(i);return it==qualities.end()?L"…":it->second;
}
static void paint_edition(DRAWITEMSTRUCT &item){
    RECT row=item.rcItem;
    bool selected=item.itemState&ODS_SELECTED;
    SetDCBrushColor(item.hDC,theme_surface());
    FillRect(item.hDC,&row,selected?GetSysColorBrush(COLOR_HIGHLIGHT):(HBRUSH)GetStockObject(DC_BRUSH));
    if(item.itemID==(UINT)-1 || !library || library->done!=1)return;
    int i=(int)item.itemData;
    if(i<0 || i>=roulette_count(library->r))return;
    int saved=SaveDC(item.hDC);
    int size=std::min(18L,row.bottom-row.top-2);
    HICON icon=nullptr;
    if(*roulette_server(library->r,i))icon=wcsncmp(roulette_path(library->r,i),L"Ampache · ",10)==0?amp_icon:nav_icon;
    if(icon)DrawIconEx(item.hDC,row.left+2,(row.top+row.bottom-size)/2,icon,size,size,0,nullptr,DI_NORMAL);
    else if(!*roulette_server(library->r,i)){
        RECT disk={row.left+4,row.top+4,row.left+size,row.bottom-4};
        FrameRect(item.hDC,&disk,GetSysColorBrush(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
    }
    row.left+=size+7;
    SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,selected?GetSysColor(COLOR_HIGHLIGHTTEXT):theme_ink());
    auto label=edition_title(i),quality=edition_quality(i);
    SIZE width{};GetTextExtentPoint32W(item.hDC,quality.c_str(),(int)quality.size(),&width);
    RECT badge=row;badge.right-=4;badge.left=std::max(row.left+(row.right-row.left)/3,badge.right-width.cx);
    DrawTextW(item.hDC,quality.c_str(),-1,&badge,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    row.right=badge.left-6;
    DrawTextW(item.hDC,label.c_str(),-1,&row,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(item.itemState&ODS_FOCUS)DrawFocusRect(item.hDC,&item.rcItem);
    RestoreDC(item.hDC,saved);
}
static void append_edition(int i,int at){
    auto label=edition_title(i)+L"   ·   "+edition_quality(i)+L"   ·   "+roulette_path(library->r,i);
    auto row=SendDlgItemMessageW(dialog,Albums,LB_INSERTSTRING,at,(LPARAM)label.c_str());
    if(row>=0)SendDlgItemMessageW(dialog,Albums,LB_SETITEMDATA,row,i);
}
static void quality_tick(){
    if(!library || library->done!=1)return;
    if(pending_quality){
        if(!pending_quality->done)return;
        qualities[pending_edition]=pending_quality->label;pending_quality.reset();
        auto count=SendDlgItemMessageW(dialog,Albums,LB_GETCOUNT,0,0);
        for(int row=0;row<count;row++)if(SendDlgItemMessageW(dialog,Albums,LB_GETITEMDATA,row,0)==pending_edition){
            auto selected=SendDlgItemMessageW(dialog,Albums,LB_GETCURSEL,0,0);
            auto top=SendDlgItemMessageW(dialog,Albums,LB_GETTOPINDEX,0,0);
            SendDlgItemMessageW(dialog,Albums,LB_DELETESTRING,row,0);
            append_edition(pending_edition,row);
            SendDlgItemMessageW(dialog,Albums,LB_SETCURSEL,selected,0);
            SendDlgItemMessageW(dialog,Albums,LB_SETTOPINDEX,top,0);break;
        }
    }
    while(quality_cursor<shown_editions.size()){
        int i=shown_editions[quality_cursor++];
        if(qualities.count(i))continue;
        pending_edition=i;pending_quality=std::make_shared<EditionQuality>();
        try{std::thread(read_quality,pending_quality,wstring(roulette_server(library->r,i)),string(roulette_album_id(library->r,i))).detach();}
        catch(...){pending_quality->label=L"Unknown";pending_quality->done=true;}
        break;
    }
}
static void list_albums(){
    shown_editions.clear();quality_cursor=0;
    SendDlgItemMessageW(dialog,Albums,LB_RESETCONTENT,0,0);
    if(!library || library->done!=1)return;
    auto it=library->albums.find(normal(selected_artist()));if(it==library->albums.end())return;
    shown_editions=it->second;
    for(int i:shown_editions){
        if(!*roulette_server(library->r,i)){
            unsigned bits,rate;roulette_resolution(library->r,i,&bits,&rate);
            qualities[i]=rabbit_quality(bits,rate,false);
        }
        append_edition(i,-1);
    }
}
static void explore(wstring artist,bool remember){
    auto first=artist.find_first_not_of(L" \t\r\n");if(first==wstring::npos)return;
    artist=artist.substr(first,artist.find_last_not_of(L" \t\r\n")-first+1);
    if(remember && (trail.empty() || normal(trail.back())!=normal(artist)))trail.push_back(artist);
    SetDlgItemTextW(dialog,Artist,artist.c_str());EnableWindow(GetDlgItem(dialog,Back),trail.size()>1);
    SendDlgItemMessageW(dialog,Similar,LB_RESETCONTENT,0,0);
    SetDlgItemTextW(dialog,Status,L"Looking up similar artists…");request(artist);list_albums();
}
static void refresh(){
    if(rendered || !result || !result->done)return;
    auto selected=SendDlgItemMessageW(dialog,Similar,LB_GETCURSEL,0,0);
    SendDlgItemMessageW(dialog,Similar,LB_RESETCONTENT,0,0);
    for(auto &artist:result->names){
        bool owned=library && library->done==1 && library->albums.count(normal(artist));
        auto label=artist+(owned?L"   ·   In your library":L"");
        SendDlgItemMessageW(dialog,Similar,LB_ADDSTRING,0,(LPARAM)label.c_str());
    }
    SendDlgItemMessageW(dialog,Similar,LB_SETCURSEL,selected,0);
    if(!trail.empty() && !result->names.empty())visited[normal(trail.back())]=result;
    SetDlgItemTextW(dialog,Status,result->message.c_str());list_albums();rendered=true;
}
#include "mix_lab.inc"
static void show_provider(HWND h){
    for(int id:{(int)Key,(int)Save,2611,2616})ShowWindow(GetDlgItem(h,id),use_lastfm?SW_SHOW:SW_HIDE);
}
static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_MEASUREITEM:
        if(w==Albums){RECT units={0,0,0,12};MapDialogRect(h,&units);
            ((MEASUREITEMSTRUCT*)l)->itemHeight=std::max(18L,units.bottom);return TRUE;}
        break;
    case WM_DRAWITEM:if(w==Albums){paint_edition(*(DRAWITEMSTRUCT*)l);return TRUE;}break;
    case WM_INITDIALOG:{
        theme_dialog(h);
        DWORD source=0,bytes=sizeof(source);
        RegGetValueW(HKEY_CURRENT_USER,provider_key,L"Provider",RRF_RT_REG_DWORD,nullptr,&source,&bytes);
        use_lastfm=source==1;
        for(auto name:{L"ListenBrainz / MusicBrainz",L"Last.fm (Pro key)"})SendDlgItemMessageW(h,2614,CB_ADDSTRING,0,(LPARAM)name);
        SendDlgItemMessageW(h,2614,CB_SETCURSEL,use_lastfm,0);show_provider(h);
        player_artist=l?(const wchar_t*)l:L"";
        CheckDlgButton(h,2612,BST_CHECKED);
        nav_icon=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2701),IMAGE_ICON,16,16,LR_SHARED);
        amp_icon=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2702),IMAGE_ICON,16,16,LR_SHARED);
        qualities.clear();shown_editions.clear();quality_cursor=0;pending_quality.reset();
        dialog=h;visited.clear();trail.clear();result.reset();rendered=false;
        SendDlgItemMessageW(h,Key,EM_SETLIMITTEXT,32,0);
        SendDlgItemMessageW(h,Artist,EM_SETLIMITTEXT,512,0);
        EnableWindow(GetDlgItem(h,Back),FALSE);
        library=std::make_shared<Snapshot>();
        try{std::thread(index_library,library).detach();}catch(...){library->done=-1;}
        SetTimer(h,1,160,nullptr);
        SetDlgItemTextW(h,Status,L"Enter an artist and choose Explore.");
        if(l && *(const wchar_t*)l)explore((const wchar_t*)l,true);
        return TRUE;
    }
    case WM_TIMER:{
        static int shown_index;
        if(library->done!=shown_index){shown_index=library->done;rendered=false;list_albums();}
        refresh();quality_tick();return TRUE;
    }
    case WM_COMMAND:{
        int id=LOWORD(w),note=HIWORD(w);
        if(id==2614 && note==CBN_SELCHANGE){
            DWORD source=SendDlgItemMessageW(h,2614,CB_GETCURSEL,0,0)==1;use_lastfm=source!=0;
            RegSetKeyValueW(HKEY_CURRENT_USER,provider_key,L"Provider",REG_DWORD,&source,sizeof(source));
            visited.clear();result.reset();show_provider(h);explore(input(h,Artist),true);return TRUE;
        }
        if(id==2613){open_mix(h);return TRUE;}
        if(id==2612){if(IsDlgButtonChecked(h,2612)==BST_CHECKED && !player_artist.empty())explore(player_artist,true);}
        else if(id==Albums && note==LBN_SELCHANGE){
            auto row=SendDlgItemMessageW(h,Albums,LB_GETCURSEL,0,0);
            if(row>=0 && library->done==1){
                int i=(int)SendDlgItemMessageW(h,Albums,LB_GETITEMDATA,row,0);
                if(i>=0 && i<roulette_count(library->r))
                    SetDlgItemTextW(h,Status,(wide(roulette_title(library->r,i))+L"   ·   "+roulette_path(library->r,i)).c_str());
            }
        }
        else if(id==2611 && MessageBoxW(h,L"Open the Last.fm website in your default browser? That browser is outside MANTRA ChickenShield protection.",L"External browser",MB_YESNO|MB_DEFBUTTON2)==IDYES){ShellExecuteW(h,L"open",L"https://www.last.fm/api/account/create",nullptr,nullptr,SW_SHOWNORMAL);}
        else if(id==Save){
            auto value=input(h,Key);bool ok=save_key(value);
            SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));SetDlgItemTextW(h,Key,L"");
            SetDlgItemTextW(h,Status,ok?L"Last.fm key saved.":L"Check your key and unlock Egg Vault if enabled.");
            if(ok){visited.clear();explore(input(h,Artist),true);}
        }else if(id==Explore)explore(input(h,Artist),true);
        else if(id==Back && trail.size()>1){trail.pop_back();explore(trail.back(),false);}
        else if(id==Similar && note==LBN_SELCHANGE)list_albums();
        else if(id==Follow || (id==Similar && note==LBN_DBLCLK)){if(SendDlgItemMessageW(h,Similar,LB_GETCURSEL,0,0)>=0)explore(selected_artist(),true);}
        else if(id==Open || (id==Albums && note==LBN_DBLCLK)){
            auto row=SendDlgItemMessageW(h,Albums,LB_GETCURSEL,0,0);
            if(row>=0 && library->done==1){
                int i=(int)SendDlgItemMessageW(h,Albums,LB_GETITEMDATA,row,0);
                if(i>=0 && i<roulette_count(library->r) && !rabbit_reveal(library->r,i,wide(roulette_title(library->r,i)).c_str()))
                    SetDlgItemTextW(h,Status,L"Album unavailable. Reopen Rabbit Hole to refresh the library.");
            }
        }else if(id==IDCANCEL)DestroyWindow(h);
        return TRUE;
    }
    case WM_CLOSE:DestroyWindow(h);return TRUE;
    case WM_DESTROY:KillTimer(h,1);roulette_cancel(library->r);library.reset();result.reset();dialog=nullptr;return TRUE;
    }
    return FALSE;
}
}
extern "C" void open_rabbit(HWND owner,const wchar_t *artist){
    if(rabbit::dialog){ShowWindow(rabbit::dialog,SW_RESTORE);SetForegroundWindow(rabbit::dialog);return;}
    auto h=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2600),owner,rabbit::proc,(LPARAM)artist);
    if(h)ShowWindow(h,SW_SHOW);
}
extern "C" void find_library_artist(HWND owner,const wchar_t *artist){
    using namespace rabbit;
    open_rabbit(owner,nullptr);
    if(!rabbit::dialog)return;
    CheckDlgButton(rabbit::dialog,2612,BST_UNCHECKED);
    result.reset();
    trail.assign(1,artist);
    EnableWindow(GetDlgItem(rabbit::dialog,Back),FALSE);
    SendDlgItemMessageW(rabbit::dialog,Similar,LB_RESETCONTENT,0,0);
    SetDlgItemTextW(rabbit::dialog,Artist,artist);
    SetDlgItemTextW(rabbit::dialog,Status,L"Albums by this artist in your library");
    list_albums();
}
extern "C" int rabbit_dialog_key(MSG *m){return rabbit::dialog && IsDialogMessageW(rabbit::dialog,m);}

extern "C" void rabbit_player_artist(const wchar_t *artist){
    using namespace rabbit;
    if(!rabbit::dialog || !*artist || normal(player_artist)==normal(artist))return;
    player_artist=artist;
    if(IsDlgButtonChecked(rabbit::dialog,2612)==BST_CHECKED && (trail.empty() || normal(trail.back())!=normal(artist)))
        explore(player_artist,true);
}
