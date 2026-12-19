// Album Forge only needs filesystem directories. Keep third-party Explorer
// context-menu handlers outside the player, including while it is playing.
namespace folder_picker {
enum { PathBox=2851, Folders, Up, Drives, New, Message, Name, Desktop };
struct State {
    fs::path current,chosen;
    bool localOnly=false;
    bool allows(const LocalStorageAccess &access,const fs::path &path) const {
        return access.allows(path) && (!localOnly || shield_plain_local(path.c_str()));
    }
};

static fs::path selected(HWND h,const State &s){
    HWND list=GetDlgItem(h,Folders);
    LRESULT row=SendMessageW(list,LB_GETCURSEL,0,0);
    if(row==LB_ERR)return s.current;
    LRESULT len=SendMessageW(list,LB_GETTEXTLEN,row,0);
    if(len==LB_ERR)return s.current;
    wstring name(len+1,L'\0');SendMessageW(list,LB_GETTEXT,row,(LPARAM)name.data());
    name.resize(len);return s.current/name;
}
static bool navigate(HWND h,State &s,const fs::path &path){
    std::error_code ec;
    LocalStorageAccess access;
    if(!s.allows(access,path)){
        SetDlgItemTextW(h,Message,L"Choose a local or USB destination.");return false;}
    fs::directory_iterator it(path,ec),end;
    if(!path.is_absolute() || ec){
        SetDlgItemTextW(h,Message,L"Could not open that folder.");return false;
    }
    s.current=path.lexically_normal();
    SetDlgItemTextW(h,PathBox,s.current.c_str());SendDlgItemMessageW(h,Folders,LB_RESETCONTENT,0,0);
    for(;it!=end && !ec;it.increment(ec)){
        std::error_code error;
        if(s.allows(access,it->path()) && it->is_directory(error))SendDlgItemMessageW(h,Folders,LB_ADDSTRING,0,(LPARAM)it->path().filename().c_str());
    }
    SetDlgItemTextW(h,Message,ec?L"Some folders could not be listed.":L"");
    return true;
}
static INT_PTR CALLBACK new_folder(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(h,DWLP_USER,l);theme_dialog(h);SetFocus(GetDlgItem(h,Name));return FALSE;
    }
    if(msg==WM_COMMAND && LOWORD(w)==IDOK){
        wstring name=field(h,Name);
        if(!valid_name(name)){SetDlgItemTextW(h,Message,L"Enter a valid folder name.");return TRUE;}
        auto &state=*(State*)GetWindowLongPtrW(h,DWLP_USER);
        auto &path=state.current;
        auto child=path/name;std::error_code ec;
        LocalStorageAccess access;
        if(!state.allows(access,child) || !fs::create_directory(child,ec)){SetDlgItemTextW(h,Message,L"Could not create that folder. Check the name and permissions.");return TRUE;}
        path=child;EndDialog(h,IDOK);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    return FALSE;
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto s=(State*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        s=(State*)l;SetWindowLongPtrW(h,DWLP_USER,l);theme_dialog(h);
        DWORD mask=GetLogicalDrives();
        for(unsigned i=0;i<26;i++)if(mask&(1u<<i)){
            wchar_t drive[]={wchar_t(L'A'+i),L':',L'\\',0};
            SendDlgItemMessageW(h,Drives,CB_ADDSTRING,0,(LPARAM)drive);
        }
        SetDlgItemTextW(h,PathBox,s->current.c_str());navigate(h,*s,s->current);return TRUE;
    }
    if(!s)return FALSE;
    if(msg==WM_CONTEXTMENU && (HWND)w==GetDlgItem(h,Folders)){
        HWND list=(HWND)w;POINT pt{(short)LOWORD(l),(short)HIWORD(l)};
        if(l==-1){GetCursorPos(&pt);}
        else{
            POINT local=pt;ScreenToClient(list,&local);
            // LB_ITEMFROMPOINT also returns the last row in the empty space below it.
            auto hit=SendMessageW(list,LB_ITEMFROMPOINT,0,MAKELPARAM(local.x,local.y));RECT bounds{};
            bool on_row=!HIWORD(hit) && SendMessageW(list,LB_GETITEMRECT,LOWORD(hit),(LPARAM)&bounds)!=LB_ERR && PtInRect(&bounds,local);
            SendMessageW(list,LB_SETCURSEL,on_row?int(LOWORD(hit)):-1,0);
        }
        HMENU menu=CreatePopupMenu();if(!menu)return TRUE;
        AppendMenuW(menu,MF_STRING,New,L"New folder…");
        auto cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,h,nullptr);
        DestroyMenu(menu);if(cmd==New)SendMessageW(h,WM_COMMAND,New,0);
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    if(msg!=WM_COMMAND)return FALSE;
    switch(LOWORD(w)){
    case Drives:
        if(HIWORD(w)==CBN_SELCHANGE)navigate(h,*s,field(h,Drives));
        break;
    case Desktop:{
        wchar_t desktop[MAX_PATH]{};
        if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY|CSIDL_FLAG_DONT_VERIFY,nullptr,0,desktop)))navigate(h,*s,desktop);
        break;}
    case Up:navigate(h,*s,s->current.parent_path());break;
    case Folders:if(HIWORD(w)==LBN_DBLCLK)navigate(h,*s,selected(h,*s));break;
    case New:
    case IDOK:{
        fs::path typed=field(h,PathBox);
        bool changed=typed!=s->current;
        if(changed && !navigate(h,*s,typed))break;
        auto dest=selected(h,*s);
        if(LOWORD(w)==New){
            State folder{dest,{},s->localOnly};
            if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2860),h,new_folder,(LPARAM)&folder)==IDOK)navigate(h,*s,folder.current);
        }else{
            std::error_code ec;
            LocalStorageAccess access;
            if(!s->allows(access,dest) || !fs::is_directory(dest,ec)){SetDlgItemTextW(h,Message,L"That folder is unavailable.");break;}
            s->chosen=dest;EndDialog(h,IDOK);
        }
        break;}
    default:return FALSE;
    }
    return TRUE;
}
}
