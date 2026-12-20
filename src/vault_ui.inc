// SPDX-License-Identifier: GPL-3.0-or-later
#include <ctime>
namespace eggui {
static HWND panel,private_view,input_window;
static bool registered;
static int displayed=-1;
static HWND clipboard_owner;
static UINT clipboard_marker;
static ULONGLONG clipboard_due;
static std::vector<MusicAccount> accounts,targets;
static std::vector<bool> revealable;
static const wchar_t *service_name(int service){
    switch(service){
    case EGG_NAV:return L"Navidrome";
    case EGG_AMP:return L"Ampache";
    case EGG_LAST:return L"Last.fm";
    case EGG_SHELF:return L"Audiobookshelf";
    case EGG_SHARE:return L"Network share";
    default:return L"Unknown";
    }
}
static void note(const wchar_t *message){if(panel)SetDlgItemTextW(panel,5221,message);}
static bool confirm(const wchar_t *text){
    return MessageBoxW(panel,text,L"Confirm Egg Vault action",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;
}
static void clear_clipboard(){
    if(!clipboard_owner || !OpenClipboard(nullptr))return;
    // Windows can synthesize text formats when the clipboard is closed.
    // Check ownership under the clipboard lock, including the vault copy marker.
    if(GetClipboardOwner()!=clipboard_owner || !IsClipboardFormatAvailable(clipboard_marker) || EmptyClipboard())
        clipboard_owner=nullptr;
    CloseClipboard();
}
static bool copy_for(const wchar_t *value,int seconds){
    size_t bytes=(wcslen(value)+1)*sizeof(*value);
    HGLOBAL data=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!data)return false;
    void *ptr=GlobalLock(data);if(!ptr){GlobalFree(data);return false;}
    memcpy(ptr,value,bytes);GlobalUnlock(data);
    bool ok=false;
    HWND owner=GetAncestor(panel,GA_ROOTOWNER);
    if(owner && OpenClipboard(owner)){
        if(EmptyClipboard()){
            // Opt out of Windows clipboard history and device roaming.
            UINT format=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
            HGLOBAL marker=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DWORD));
            if(format && marker && SetClipboardData(format,marker))ok=SetClipboardData(CF_UNICODETEXT,data)!=nullptr;
            else if(marker)GlobalFree(marker);
            if(ok){
                clipboard_owner=owner;
                clipboard_marker=format;
                clipboard_due=GetTickCount64()+seconds*1000;
            }
        }
        CloseClipboard();
    }
    if(!ok){ptr=GlobalLock(data);if(ptr){SecureZeroMemory(ptr,bytes);GlobalUnlock(data);}GlobalFree(data);}
    return ok;
}
struct Prompt {
    const wchar_t *message;
    wchar_t *out;
    int capacity;
    int *policy;
};
static INT_PTR CALLBACK input_proc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto *p=(Prompt*)GetWindowLongPtrW(h,DWLP_USER);
    if(m==WM_INITDIALOG){
        p=(Prompt*)l;SetWindowLongPtrW(h,DWLP_USER,l);theme_dialog(h);input_window=h;
        SetDlgItemTextW(h,5301,p->message);
        SendDlgItemMessageW(h,5302,EM_SETLIMITTEXT,p->capacity-1,0);
        if(!p->policy)ShowWindow(GetDlgItem(h,5303),SW_HIDE);
        else CheckDlgButton(h,5303,*p->policy?BST_CHECKED:BST_UNCHECKED);
        SetWindowDisplayAffinity(h,0x11);return TRUE;
    }
    if(m==WM_CLOSE || (m==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))){
        bool accept=m==WM_COMMAND && LOWORD(w)==IDOK;
        if(accept && p){
            if(!GetDlgItemTextW(h,5302,p->out,p->capacity))return TRUE;
            if(p->policy)*p->policy=IsDlgButtonChecked(h,5303)==BST_CHECKED;
        }
        SetDlgItemTextW(h,5302,L"");SendDlgItemMessageW(h,5302,EM_EMPTYUNDOBUFFER,0,0);
        input_window=nullptr;EndDialog(h,accept?IDOK:IDCANCEL);return TRUE;
    }
    return FALSE;
}
template<size_t N>static bool ask(const wchar_t *label,wchar_t (&value)[N],int *policy=nullptr){
    Prompt p{label,value,(int)N,policy};
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5300),panel,input_proc,(LPARAM)&p)==IDOK;
}
static bool new_password(wchar_t (&pass)[256]){
    VaultBuffer repeat;if(!repeat.q)return false;
    if(!ask(L"New master password (12 or more characters). A forgotten password can make the vault and backups unrecoverable.",pass))return false;
    if(wcslen(pass)<12){note(L"Enter at least 12 characters.");return false;}
    if(!ask(L"Confirm the new master password.",repeat.q->pass))return false;
    if(wcscmp(pass,repeat.q->pass)){note(L"The two passwords differ.");return false;}
    return true;
}
static INT_PTR CALLBACK view_proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_INITDIALOG){
        theme_dialog(h);private_view=h;SetWindowLongPtrW(h,DWLP_USER,l);
        SetWindowDisplayAffinity(h,0x11);
        if(!SetTimer(h,1,((EggRequest*)l)->seconds*1000,nullptr)){private_view=nullptr;EndDialog(h,0);}
        return TRUE;
    }
    if(m==WM_DRAWITEM && w==5306){
        auto *d=(DRAWITEMSTRUCT*)l;auto *r=(EggRequest*)GetWindowLongPtrW(h,DWLP_USER);
        SetDCBrushColor(d->hDC,theme_surface());FillRect(d->hDC,&d->rcItem,(HBRUSH)GetStockObject(DC_BRUSH));
        SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,theme_ink());
        if(r)DrawTextW(d->hDC,r->secret,-1,&d->rcItem,DT_NOPREFIX|DT_WORDBREAK|DT_EDITCONTROL);
        return TRUE;
    }
    if(m==WM_TIMER || m==WM_CLOSE || (m==WM_ACTIVATE && LOWORD(w)==WA_INACTIVE) ||
       (m==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))){
        private_view=nullptr;EndDialog(h,0);return TRUE;
    }
    return FALSE;
}
static void select_row(){
    size_t i=(size_t)SendDlgItemMessageW(panel,5206,LB_GETCURSEL,0,0);
    bool chosen=i<accounts.size();
    SetDlgItemTextW(panel,5207,chosen?accounts[i].url.c_str():L"");
    for(int id=5208;id<=5211;++id)EnableWindow(GetDlgItem(panel,id),chosen && (id<5210 || revealable[i]));
}
static void free_legacy(PCREDENTIALW c){
    if(c->CredentialBlob)SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);
}
static void fill_targets(){
    targets.clear();SendDlgItemMessageW(panel,5212,CB_RESETCONTENT,0,0);
    targets.push_back(last_account);
    {
        std::lock_guard<std::mutex> guard(vault_accounts_lock);
        for(const auto &pair:vault_accounts)targets.push_back(pair.second);
    }
    // Only MANTRA's own generic share entries are eligible for migration.
    DWORD count=0;PCREDENTIALW *entries=nullptr;
    const wstring prefix=L"MANTRA/ChickenShield";
    if(CredEnumerateW(L"MANTRA/ChickenShield*",0,&count,&entries)){
        for(DWORD i=0;i<count;++i){
            auto *c=entries[i];free_legacy(c);
            if(c->Type!=CRED_TYPE_GENERIC || !c->UserName || !c->TargetName)continue;
            wstring target=c->TargetName;
            if(target.compare(0,prefix.size(),prefix))continue;
            auto root=target.substr(prefix.size());if(root.compare(0,2,L"\\\\"))continue;
            auto lower=root;CharLowerBuffW(lower.data(),(DWORD)lower.size());
            targets.push_back({EGG_SHARE,L"smb/"+lower,c->UserName,root});
        }
        CredFree(entries);
    }
    for(const auto &a:targets){
        auto text=wstring(service_name(a.service))+L"  /  "+a.user+L"  /  "+a.url;
        SendDlgItemMessageW(panel,5212,CB_ADDSTRING,0,(LPARAM)text.c_str());
    }
    SendDlgItemMessageW(panel,5212,CB_SETCURSEL,0,0);
}
static void refresh(){
    displayed=EggVault(EGG_STATE,nullptr);
    bool unlocked=displayed==EGG_OPEN,empty=displayed==EGG_NONE;
    SetDlgItemTextW(panel,5201,unlocked?L"Egg Vault   /   Unlocked":empty?L"Egg Vault   /   Set up":displayed==EGG_LOCKED?L"Egg Vault   /   Locked":L"Egg Vault   /   Unavailable");
    EnableWindow(GetDlgItem(panel,5202),empty && registered);
    EnableWindow(GetDlgItem(panel,5203),displayed==EGG_LOCKED && registered);
    for(int i=5204;i<=5218;++i)EnableWindow(GetDlgItem(panel,i),unlocked);
    EnableWindow(GetDlgItem(panel,5219),(empty || unlocked) && registered);
    EnableWindow(GetDlgItem(panel,5220),displayed>0);
    SendDlgItemMessageW(panel,5206,LB_RESETCONTENT,0,0);
    SendDlgItemMessageW(panel,5212,CB_RESETCONTENT,0,0);
    SetDlgItemTextW(panel,5215,L"");SetDlgItemTextW(panel,5216,L"");
    accounts.clear();targets.clear();revealable.clear();
    if(unlocked){
        fill_targets();
        EggRequest r{};
        for(int i=0;i<512;++i){
            r.index=i;if(EggVault(EGG_ROW,&r)!=1)break;
            accounts.push_back({r.service,r.id,r.account,r.destination});
            revealable.push_back(r.policy!=0);
            wchar_t stamp[48]=L"No successful use recorded";
            if(r.used){time_t t=r.used;struct tm dt={};if(!localtime_s(&dt,&t))wcsftime(stamp,48,L"%Y-%m-%d %H:%M",&dt);}
            wstring row=wstring(service_name(r.service))+L"    /    "+r.account+(r.policy?L"    /    Revealable    /    ":L"    /    Use Only    /    ")+stamp;
            SendDlgItemMessageW(panel,5206,LB_ADDSTRING,0,(LPARAM)row.c_str());
        }
        SetDlgItemInt(panel,5215,r.minutes,FALSE);SetDlgItemInt(panel,5216,r.seconds,FALSE);
        SendDlgItemMessageW(panel,5206,LB_SETCURSEL,0,0);
    }
    select_row();
    note(!registered?L"Windows session notifications unavailable. Reopen MANTRA before unlocking.":
        unlocked?L"Use Only is the default. Add servers under Sources. Saved share logins can be migrated here.":
        empty?L"Use a master password and this Windows account. Existing Windows logins can be migrated individually.":
        L"Unlock for new authenticated requests. An open stream can finish until it needs to reconnect.");
}
static bool migrate(const MusicAccount &a,EggRequest &q){
    if(!confirm((L"Copy the saved Windows login for "+a.user+L" at "+a.url+L" into Egg Vault as Use Only?").c_str()))return false;
    wstring target=a.service==EGG_SHARE?L"MANTRA/ChickenShield"+a.url:
        a.service==EGG_LAST?L"MANTRA/Last.fm/Discovery":L"MANTRA/Navidrome/"+a.id.substr(7);
    PCREDENTIALW c=nullptr;
    if(!CredReadW(target.c_str(),CRED_TYPE_GENERIC,0,&c))return false;
    bool valid=c->CredentialBlob && c->CredentialBlobSize && c->CredentialBlobSize<sizeof(q.secret) &&
        c->CredentialBlobSize%sizeof(wchar_t)==0;
    if(a.service!=EGG_LAST)valid=valid && c->UserName && a.user==c->UserName;
    if(a.service==EGG_NAV || a.service==EGG_AMP)valid=valid && c->Comment && same_login(c->Comment,c->UserName,a.url,a.user);
    if(valid){
        memcpy(q.secret,c->CredentialBlob,c->CredentialBlobSize);
        valid=wcslen(q.secret)*sizeof(wchar_t)==c->CredentialBlobSize;
        if(a.service==EGG_LAST)valid=valid && c->CredentialBlobSize==64 && wcsspn(q.secret,L"0123456789abcdefABCDEF")==32;
    }
    free_legacy(c);CredFree(c);
    // Import reopens the DPAPI file and compares the authenticated envelope.
    // The original remains available for interruption recovery and older copies.
    return valid && EggVault(EGG_IMPORT,&q)==1;
}
static bool select_backup(EggRequest &r,bool save){
    OPENFILENAMEW dialog={sizeof(dialog)};
    dialog.hwndOwner=panel;dialog.lpstrFile=r.path;dialog.nMaxFile=ARRAYSIZE(r.path);
    dialog.lpstrTitle=save?L"Save encrypted Egg Vault backup locally":L"Restore local Egg Vault backup";
    dialog.lpstrDefExt=L"eggbak";dialog.lpstrFilter=L"Encrypted Egg Vault backup\0*.eggbak\0\0";
    dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!shield_file_picker(&dialog,save,FALSE))return false;
    if(!shield_plain_local(r.path)){note(L"Choose a local or USB path ending in .eggbak.");return false;}
    return true;
}
static void command(int id){
    if(id==5204){
        EggVault(EGG_LOCK,nullptr);
        clear_clipboard();refresh();return;
    }
    VaultBuffer buf;if(!buf.q){note(L"Protected input memory unavailable.");return;}
    EggRequest &q=*buf.q;
    int op=0;
    auto master=[&](){return ask(L"Enter your current Egg Vault master password.",q.pass);};
    if(id==5202){if(!registered || !new_password(q.pass))return;op=EGG_CREATE;}
    else if(id==5203){if(!registered || !master())return;op=EGG_UNLOCK;}
    else if(id==5205){if(!master() || !new_password(q.next))return;op=EGG_CHANGE;}
    else if(id==5217){
        // An empty or malformed field must never silently turn off locking.
        wchar_t minutes[6]={};
        int n=GetDlgItemTextW(panel,5215,minutes,ARRAYSIZE(minutes));
        q.minutes=GetDlgItemInt(panel,5215,nullptr,FALSE);q.seconds=GetDlgItemInt(panel,5216,nullptr,FALSE);
        if(n<1 || n>4 || wcsspn(minutes,L"0123456789")!=(size_t)n || q.minutes>1440 || q.seconds<3 || q.seconds>120){
            note(L"Use 0 for no timer or 1–1440 minutes for auto-lock. Hide / clear must be 3–120 seconds.");return;
        }
        op=EGG_OPTIONS;
    }else if(id==5218 || id==5219){
        bool save=id==5218;
        if(!registered || !select_backup(q,save))return;
        if(displayed==EGG_OPEN && !master())return;
        if(!save){
            if(!confirm(L"Replace the vault with this backup and use the backup password? More recent entries will be lost."))return;
            if(!ask(L"Enter the master password used when the backup was made.",q.next))return;
        }
        op=save?EGG_BACKUP:EGG_RESTORE;
    }else if(id==5220){
        if(!confirm(L"Remove this entire local vault, including all its passwords? You will need a backup or new credentials. Existing Windows copies remain."))return;
        if(!ask(L"Type RESET to permanently remove this local vault.",q.pass) || wcscmp(q.pass,L"RESET"))return;
        clear_clipboard();op=EGG_RESET;
    }else if((id>=5208 && id<=5211) || id==5213 || id==5214){
        bool add=id>=5213;
        size_t i=add?(size_t)SendDlgItemMessageW(panel,5212,CB_GETCURSEL,0,0):
                     (size_t)SendDlgItemMessageW(panel,5206,LB_GETCURSEL,0,0);
        auto &list=add?targets:accounts;if(i>=list.size())return;
        auto account=list[i];if(!account.fill(q)){note(L"Account information is too long.");return;}
        if(id==5214){
            bool ok=migrate(account,q);refresh();
            note(ok?L"Verified encrypted copy saved. The original remains in Windows Credential Manager for recovery.":
                L"Migration cancelled or no matching Windows login. A different vault secret cannot be overwritten by migration.");
            return;
        }
        if(id==5208 || id==5213){
            if(add && std::any_of(accounts.begin(),accounts.end(),[&](const auto &a){return a.id==account.id;})){
                note(L"Select this account above and choose Edit secret.");return;
            }
            q.policy=!add && revealable[i];
            if(!ask((L"Enter a new secret for "+account.user+L" at "+account.url+L". Leave the box clear for Use Only.").c_str(),q.secret,&q.policy))return;
            if(account.service==EGG_LAST && (wcslen(q.secret)!=32 || wcsspn(q.secret,L"0123456789abcdefABCDEF")!=32)){
                note(L"Enter a 32-character hexadecimal Last.fm API key.");return;
            }
            if(q.policy && !master())return;
            op=EGG_PUT;
        }else if(id==5209){
            if(!confirm((L"Delete the vault login for "+account.user+L" at "+account.url+L"?").c_str()))return;
            op=EGG_DELETE;
        }else{
            if(!revealable[i] || !master())return;
            q.seconds=15;
            EggRequest settings={};if(EggVault(EGG_ROW,&settings)!=1)return;
            q.seconds=settings.seconds;
            if(EggVault(EGG_REVEAL,&q)!=1){note(L"Reauthentication failed or access denied.");return;}
            if(id==5210)DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5305),panel,view_proc,(LPARAM)&q);
            else note(copy_for(q.secret,q.seconds)?L"Copied temporarily. Other applications can read the clipboard.":L"Copy failed.");
            return;
        }
    }
    if(!op)return;
    bool ok=EggVault(op,&q)==1;refresh();
    if(!ok)note(L"Operation failed. Check the password, account, file and other open MANTRA windows.");
    else if(op==EGG_BACKUP)note(L"Encrypted backup saved. Keep its master password for recovery.");
    else if(op==EGG_RESTORE)note(L"Backup verified and restored. Use the backup password to unlock.");
}
static INT_PTR CALLBACK dialog(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_INITDIALOG){panel=h;theme_dialog(h);refresh();return TRUE;}
    if(m==WM_CLOSE || (m==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))){
        accounts.clear();targets.clear();revealable.clear();panel=nullptr;EndDialog(h,0);return TRUE;
    }
    if(m==WM_COMMAND && LOWORD(w)==5206 && HIWORD(w)==LBN_SELCHANGE){select_row();return TRUE;}
    if(m==WM_COMMAND && HIWORD(w)==BN_CLICKED && LOWORD(w)>=5202 && LOWORD(w)<=5220){
        command(LOWORD(w));return TRUE;
    }
    return FALSE;
}
}
extern "C" void egg_init(){
    wchar_t base[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA|CSIDL_FLAG_DONT_VERIFY,nullptr,0,base)))return;
    auto folder=fs::path(base)/L"MANTRA",path=folder/L"egg-v1.dat";
    if(path.wstring().size()>=MAX_PATH || !shield_plain_local(path.c_str()))return;
    std::error_code ec;fs::create_directories(folder,ec);if(ec)return;
    EggRequest req={};wcscpy(req.path,path.c_str());EggVault(EGG_INIT,&req);
}
extern "C" void egg_registered(BOOL enabled){eggui::registered=enabled!=FALSE;}
extern "C" void egg_panel(HWND h){
    if(!eggui::panel)DialogBoxW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5200),h,eggui::dialog);
}
extern "C" void egg_tick(BOOL lock){
    using namespace eggui;
    static ULONGLONG check=0;
    if(!lock && GetTickCount64()<check)return;
    check=GetTickCount64()+400;
    if(lock)EggVault(EGG_LOCK,nullptr);
    int status=EggVault(EGG_STATE,nullptr);
    if(lock || status!=EGG_OPEN || GetTickCount64()>=clipboard_due)clear_clipboard();
    if(lock || (status!=EGG_OPEN && displayed==EGG_OPEN)){
        if(private_view)SendMessageW(private_view,WM_CLOSE,0,0);
        if(input_window)SendMessageW(input_window,WM_CLOSE,0,0);
    }
    if(panel && displayed!=status)refresh();
}
