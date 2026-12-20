// SPDX-License-Identifier: GPL-3.0-or-later
namespace shelf {
struct Browser {
    Api api;
    MusicAccount profile{};
    VaultBuffer login;
    std::vector<std::pair<string,wstring>> items;
    HANDLE thread=nullptr;
    int action=0;
    bool connected=false,ok=false,fresh=false;
    const WCHAR *error=nullptr;
    string id;
    wstring path;
    bool connect(){
        if(!api.setup(profile) || !api.login(fresh?login.q:nullptr))return false;
        if(fresh){
            if(!profile.fill(*login.q))return false;
            login.q->policy=0;
            if(EggVault(EGG_PUT,login.q)!=1){error=L"Egg Vault could not save this login.";return false;}
        }
        vault_used(profile);
        Json doc;
        if(!api.get("/api/me/items-in-progress?limit=200",doc) || !field(doc,"libraryItems").is<picojson::array>())return false;
        items.clear();
        for(const auto &item:array(doc,"libraryItems")){
            auto key=str(item,"id");
            if(str(item,"mediaType")!="book" || !identifier(key))continue;
            const auto &meta=field(field(item,"media"),"metadata");
            auto text=wide(str(meta,"title")+"  ·  "+str(meta,"authorName"));
            items.push_back({key,text.substr(0,350)});
            if(items.size()==200)break;
        }
        return true;
    }
    bool open(){
        LocalStorageAccess access;
        if(access.status!=ERROR_SUCCESS || !api.allowed())return false;
        Link link;
        if(findLink(api,id,link)){
            if(existing(link)){path=link.path;return true;}
            error=L"Linked file missing or changed. Restore it before using this edition.";return false;
        }
        if(action==6209){error=L"No verified copy. Link the selected local file or download a new copy.";return false;}
        link.accountId=api.a.id;link.user=api.user;link.path=path;
        if(!api.describe(id,link.ed))return false;
        Transfer transfer;
        if(transfer.run(api,link,action==6210))return true;
        error=L"Link failed. Check permission, edition, duration, file extension and free space. Existing files are never replaced.";
        return false;
    }
    static DWORD WINAPI run(void *ptr){
        auto &self=*static_cast<Browser*>(ptr);
        try{self.ok=self.action==6205?self.connect():self.open();}
        catch(...){self.ok=false;}
        if(self.login.q)SecureZeroMemory(self.login.q,sizeof(EggRequest));
        return 0;
    }
    void note(HWND h,const WCHAR *s){SetDlgItemTextW(h,6211,s);}
    void buttons(HWND h){
        for(int i=6201;i<=6212;i++)if(i!=6211)
            EnableWindow(GetDlgItem(h,i),!thread && (i<6206 || i==6212 || connected));
        SetDlgItemTextW(h,IDCANCEL,thread?L"Cancel":L"Close");
        for(int i=6201;i<=6203;i++)EnableWindow(GetDlgItem(h,i),!thread && !connected && profile.id.empty());
        SetDlgItemTextW(h,6205,connected?L"Refresh":profile.id.empty()?L"Save login and connect":L"Connect");
    }
    void show(HWND h){
        if(!connected && account(profile)){
            SetDlgItemTextW(h,6201,profile.url.c_str());
            SetDlgItemTextW(h,6202,profile.user.c_str());
            note(h,L"Use Egg Vault to edit or delete the saved login. Connect to load Continue Listening.");
        }
        buttons(h);
    }
    void start(HWND h,int cmd){
        if(thread)return;
        if(EggVault(EGG_STATE,nullptr)!=EGG_OPEN){note(h,L"Set up or unlock Egg Vault first.");return;}
        if(cmd==6205){
            fresh=profile.id.empty();
            if(fresh){
                WCHAR server[514],name[257];
                GetDlgItemTextW(h,6201,server,514);GetDlgItemTextW(h,6202,name,257);
                wstring url=server;
                while(url.size()>8 && url.back()=='/')url.pop_back();
                auto key=guid();
                if(!login.q || !endpoint(utf8(url)) || !*name || key.empty() || !GetDlgItemTextW(h,6203,login.q->secret,2049)){
                    note(h,L"Enter an HTTPS server, local username and password. A simple base path is supported.");return;
                }
                SetDlgItemTextW(h,6203,L"");
                profile={EGG_SHELF,L"shelf/"+key,name,url};
            }
            connected=false;
        }else{
            if(!connected)return;
            WCHAR key[102];GetDlgItemTextW(h,6207,key,102);id=utf8(key);
            if(!identifier(id)){note(h,L"Choose a book or enter its library item ID.");return;}
            if(cmd==6208 && path.empty()){note(h,L"Use Browse in Storyteller first to choose the local copy.");return;}
            if(cmd==6210){
                WCHAR dest[MAX_PATH]={};
                OPENFILENAMEW p{};p.lStructSize=sizeof(p);p.hwndOwner=h;p.lpstrFile=dest;p.nMaxFile=MAX_PATH;
                p.lpstrTitle=L"Save a NEW file with the same M4B or M4A extension";
                p.lpstrFilter=L"Audiobooks\0*.m4b;*.m4a\0";p.Flags=OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_PATHMUSTEXIST;
                if(!shield_file_picker(&p,TRUE,FALSE))return;
                path=dest;
            }
        }
        error=nullptr;ok=false;action=cmd;api.policy.cancelled=false;
        if(SetTimer(h,2,100,nullptr))thread=CreateThread(nullptr,0,run,this,0,nullptr);
        if(!thread){KillTimer(h,2);note(h,L"Cannot start the sync worker.");return;}
        buttons(h);note(h,cmd==6205?L"Contacting Audiobookshelf…":L"Checking the edition and local copy…");
    }
    void done(HWND h){
        if(!thread || WaitForSingleObject(thread,0)!=WAIT_OBJECT_0)return;
        CloseHandle(thread);thread=nullptr;KillTimer(h,2);
        if(ok && action!=6205){EndDialog(h,IDOK);return;}
        if(action==6205){
            connected=ok;
            SendDlgItemMessageW(h,6206,CB_RESETCONTENT,0,0);
            SetDlgItemTextW(h,6207,L"");
            if(ok){
                for(auto &item:items)SendDlgItemMessageW(h,6206,CB_ADDSTRING,0,(LPARAM)item.second.c_str());
                if(!items.empty()){
                    SendDlgItemMessageW(h,6206,CB_SETCURSEL,0,0);
                    SetDlgItemTextW(h,6207,wide(items[0].first).c_str());
                }
            }else if(fresh){profile={};account(profile);}
        }
        buttons(h);
        note(h,!ok?(error?error:api.error):items.empty()?L"No books in progress. Enter a library item ID to begin.":
             L"Open a verified copy, link your current file or choose a new download. Linked books share listening time, bookmarks and progress.");
    }
    void cancel(){
        api.policy.cancelled=true;
        if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
    }
    ~Browser(){cancel();}
};
static INT_PTR CALLBACK browserDialog(HWND h,UINT m,WPARAM w,LPARAM l){
    auto b=(Browser*)GetWindowLongPtrW(h,DWLP_USER);
    if(m==WM_INITDIALOG){
        b=(Browser*)l;SetWindowLongPtrW(h,DWLP_USER,l);theme_dialog(h);
        SendDlgItemMessageW(h,6201,EM_SETLIMITTEXT,512,0);
        SendDlgItemMessageW(h,6202,EM_SETLIMITTEXT,256,0);
        SendDlgItemMessageW(h,6203,EM_SETLIMITTEXT,2048,0);
        SendDlgItemMessageW(h,6207,EM_SETLIMITTEXT,100,0);
        b->show(h);return TRUE;
    }
    if(!b)return FALSE;
    if(m==WM_DESTROY){b->cancel();return TRUE;}
    if(m==WM_CLOSE || (m==WM_COMMAND && LOWORD(w)==IDCANCEL)){
        b->cancel();EndDialog(h,IDCANCEL);return TRUE;
    }
    if(m==WM_TIMER){b->done(h);return TRUE;}
    if(m!=WM_COMMAND || b->thread)return FALSE;
    int cmd=LOWORD(w);
    if(cmd==6204){egg_panel(h);b->show(h);return TRUE;}
    if(cmd==6206 && HIWORD(w)==CBN_SELCHANGE){
        size_t row=(size_t)SendDlgItemMessageW(h,6206,CB_GETCURSEL,0,0);
        if(row<b->items.size())SetDlgItemTextW(h,6207,wide(b->items[row].first).c_str());
        return TRUE;
    }
    if(cmd==6212){
        BookLast last{};
        LocalStorageAccess access;
        if(access.status==ERROR_SUCCESS && !b->path.empty() && shield_plain_local(b->path.c_str())){
            File file;file.h=CreateFileW(b->path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
            BY_HANDLE_FILE_INFORMATION info{};Link link;
            if(file.h!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(file.h,&info) &&
               book_identity(&info,last.identity) && load(last.identity,link)){
                if(MessageBoxW(h,L"Unlink this file and discard unsent sync changes? Local audio, position and bookmarks stay here.",
                    L"Storyteller",MB_YESNO|MB_DEFBUTTON2)==IDYES)
                    b->note(h,RegDeleteKeyValueW(HKEY_CURRENT_USER,links,last.identity)==ERROR_SUCCESS?L"Local only.":L"Unlink failed.");
                return TRUE;
            }
        }
        b->note(h,L"No link for the selected local file.");return TRUE;
    }
    if(cmd==6205 || (cmd>=6208 && cmd<=6210)){b->start(h,cmd);return TRUE;}
    return FALSE;
}
}
extern "C" BOOL shelf_browser(HWND h,WCHAR *path){
    try{
        shelf::Browser b;b.path=path;
        if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(6200),h,shelf::browserDialog,(LPARAM)&b)!=IDOK ||
           b.path.empty() || b.path.size()>=MAX_PATH)return FALSE;
        wcscpy(path,b.path.c_str());return TRUE;
    }catch(...){return FALSE;}
}
