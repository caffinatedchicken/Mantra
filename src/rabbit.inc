// SPDX-License-Identifier: GPL-3.0-or-later
#include <thread>
#include "roulette.h"
#include "rabbit_library.h"
extern "C" Roulette *rabbit_library();
extern "C" int rabbit_reveal(const Roulette*,int,const wchar_t*);
namespace rabbit {
enum {Artist=2601,Explore,Back,Similar,Follow,Albums,Open,Key,Save,Status};
static HWND dialog;
static const wchar_t target[]=L"MANTRA/Last.fm/Discovery";
struct Snapshot{
    Roulette *r=rabbit_library();
    std::map<wstring,std::vector<int>> albums;
    std::atomic<int> done{0};
    ~Snapshot(){roulette_free(r);}
};
struct Result{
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
    CREDENTIALW *c=nullptr;if(!CredReadW(target,CRED_TYPE_GENERIC,0,&c))return {};
    wstring value;
    if(c->CredentialBlobSize==64)value.assign((const wchar_t*)c->CredentialBlob,32);
    SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);CredFree(c);return value;
}
static bool save_key(wstring &s){
    if(!valid_key(s))return false;
    CREDENTIALW c{};c.Type=CRED_TYPE_GENERIC;c.TargetName=(wchar_t*)target;
    c.Persist=CRED_PERSIST_LOCAL_MACHINE;c.CredentialBlob=(BYTE*)s.data();c.CredentialBlobSize=64;
    return CredWriteW(&c,0)!=FALSE;
}
static bool parse_names(const std::vector<BYTE> &bytes,Result &out){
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
                if(depth==1)inside=!wcscmp(n,L"similarartists");
                name=inside && depth==3 && !wcscmp(n,L"name");
            }else if(name && (type==XmlNodeType_Text || type==XmlNodeType_CDATA)){
                const wchar_t *v=nullptr;UINT len=0;xml->GetValue(&v,&len);
                if(v && len && len<=512 && out.names.size()<20)out.names.emplace_back(v,len);
            }else if(type==XmlNodeType_EndElement)name=false;
        }
        xml->Release();
    }
    stream->Release();return ok && hr==S_FALSE;
}
static void lookup(const wstring &artist,const wstring &key,Result &out){
    Request r;r.session.h=WinHttpOpen(L"MANTRA/0.38",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
    if(!r.session.h)return;
    WinHttpSetTimeouts(r.session.h,5000,7000,7000,9000);
    r.conn.h=WinHttpConnect(r.session.h,L"ws.audioscrobbler.com",443,0);if(!r.conn.h)return;
    auto path=L"/2.0/?method=artist.getsimilar&limit=12&autocorrect=1&artist="+wide(encoded(utf8(artist)))+L"&api_key="+key;
    r.req.h=WinHttpOpenRequest(r.conn.h,L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE);
    SecureZeroMemory(path.data(),path.size()*sizeof(wchar_t));
    DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!r.req.h || !WinHttpSetOption(r.req.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects)) ||
       !WinHttpSendRequest(r.req.h,nullptr,0,nullptr,0,0,0) || !WinHttpReceiveResponse(r.req.h,nullptr))return;
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(r.req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr))return;
    if(status!=200){out.message=L"Last.fm returned HTTP "+std::to_wstring(status)+L". Check the key or try again later.";return;}
    BYTE chunk[8192];DWORD count;
    std::vector<BYTE> bytes;
    do{
        if(!WinHttpReadData(r.req.h,chunk,sizeof(chunk),&count) || bytes.size()+count>512*1024)return;
        bytes.insert(bytes.end(),chunk,chunk+count);
    }while(count);
    if(parse_names(bytes,out))out.message=out.names.empty()?L"No similar artists found.":L"Select an artist to see its albums, or double-click to follow.";
}
static void request(wstring artist){
    rendered=false;
    auto cached=visited.find(normal(artist));
    if(cached!=visited.end()){result=cached->second;return;}
    auto next=std::make_shared<Result>();result=next;
    auto key=saved_key();
    if(!valid_key(key)){next->message=L"Add your Last.fm API key below to look up similar artists.";next->done=true;return;}
    try{std::thread([next,artist,key=std::move(key)]() mutable{
        HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        try{next->message=L"Lookup failed. Check your connection and Last.fm key.";lookup(artist,key,*next);}catch(...){}
        SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
        if(SUCCEEDED(com))CoUninitialize();next->done=true;
    }).detach();}catch(...){next->message=L"Could not start lookup.";next->done=true;}
}
static wstring selected_artist(){
    auto i=SendDlgItemMessageW(dialog,Similar,LB_GETCURSEL,0,0);
    if(result && result->done && i>=0 && (size_t)i<result->names.size())return result->names[i];
    return trail.empty()?L"":trail.back();
}
static void list_albums(){
    SendDlgItemMessageW(dialog,Albums,LB_RESETCONTENT,0,0);
    if(!library || library->done!=1)return;
    auto it=library->albums.find(normal(selected_artist()));if(it==library->albums.end())return;
    for(int i:it->second){
        auto label=wide(roulette_title(library->r,i))+L"   ·   "+roulette_path(library->r,i);
        auto row=SendDlgItemMessageW(dialog,Albums,LB_ADDSTRING,0,(LPARAM)label.c_str());
        if(row>=0)SendDlgItemMessageW(dialog,Albums,LB_SETITEMDATA,row,i);
    }
}
static void explore(const wstring &artist,bool remember){
    if(normal(artist).empty())return;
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
static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_INITDIALOG:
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
    case WM_TIMER:{
        static int shown_index;
        if(library->done!=shown_index){shown_index=library->done;rendered=false;list_albums();}
        refresh();return TRUE;
    }
    case WM_COMMAND:{
        int id=LOWORD(w),note=HIWORD(w);
        if(id==2611){ShellExecuteW(h,L"open",L"https://www.last.fm/api/account/create",nullptr,nullptr,SW_SHOWNORMAL);}
        else if(id==Save){
            auto value=input(h,Key);bool ok=save_key(value);
            SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));SetDlgItemTextW(h,Key,L"");
            SetDlgItemTextW(h,Status,ok?L"API key saved in Windows Credential Manager.":L"Enter a valid 32-character Last.fm API key.");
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
extern "C" int rabbit_dialog_key(MSG *m){return rabbit::dialog && IsDialogMessageW(rabbit::dialog,m);}
