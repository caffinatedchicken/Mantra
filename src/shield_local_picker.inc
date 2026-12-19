// SPDX-License-Identifier: GPL-3.0-or-later
// Native local opens only. Do not initialize Explorer, shell extensions,
// recent items or thumbnail providers in either protected route.
namespace shield_local_picker {
namespace fs=std::filesystem;
enum { Entry=2881, Status=2882, Drives=5781, Back, Up, Desktop, Downloads, Music,
       Current, Folders, Files, Filter };
struct View {
    OPENFILENAMEW *ofn;
    const wchar_t *pattern;
    fs::path current;
    std::vector<fs::path> history;
};

static bool local(const fs::path &path){
    const auto &s=path.native();
    return s.size()>=3 && s.size()<MAX_PATH && s[1]==L':' && s[2]==L'\\' &&
           s.find_first_of(L"*?")==wstring::npos && shield_plain_local(s.c_str());
}
static bool available(DWORD attr){
    return attr!=INVALID_FILE_ATTRIBUTES &&
        !(attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_DEVICE));
}
static void note(HWND h,const wchar_t *s){SetDlgItemTextW(h,Status,s);}
static fs::path shortcut(int id){
    // Read the configured location without asking the shell to verify it.
    const wchar_t *key=id==Desktop?L"Desktop":id==Music?L"My Music":
        L"{374DE290-123F-4565-9164-39C4925E467B}";
    wchar_t value[MAX_PATH]={};DWORD bytes=sizeof(value);
    LONG result=RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders",
        key,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,nullptr,value,&bytes);
    if(result==ERROR_SUCCESS)return value;
    if(result!=ERROR_FILE_NOT_FOUND && result!=ERROR_PATH_NOT_FOUND)return {};
    DWORD n=GetEnvironmentVariableW(L"USERPROFILE",value,MAX_PATH);
    if(!n || n>=MAX_PATH)return {};
    return fs::path(value)/(id==Desktop?L"Desktop":id==Music?L"Music":L"Downloads");
}
static void drive_selection(HWND h,const View &v){
    wstring root=v.current.root_path().wstring();
    auto row=root.empty()?CB_ERR:SendDlgItemMessageW(h,Drives,CB_FINDSTRINGEXACT,-1,(LPARAM)root.c_str());
    SendDlgItemMessageW(h,Drives,CB_SETCURSEL,row,0);
}
static bool navigate(HWND h,View &v,fs::path path,bool remember=true){
    if(path.has_relative_path() && !path.has_filename())path=path.parent_path();
    if(!local(path) || path.native().size()+2>=MAX_PATH){
        note(h,L"Only local folders and USB drives are available here.");return false;
    }
    DWORD attr=GetFileAttributesW(path.c_str());
    if(!available(attr) || !(attr&FILE_ATTRIBUTE_DIRECTORY)){
        note(h,L"Folder unavailable. Choose another location.");return false;
    }
    WIN32_FIND_DATAW data{};
    HANDLE search=FindFirstFileW((path/L"*").c_str(),&data);
    if(search==INVALID_HANDLE_VALUE && GetLastError()!=ERROR_FILE_NOT_FOUND){
        note(h,L"Cannot list that folder. Check access and drive availability.");return false;
    }
    if(remember && !v.current.empty() && v.current!=path)v.history.push_back(v.current);
    v.current=path;
    SetDlgItemTextW(h,Current,path.c_str());
    SetDlgItemTextW(h,Entry,L"");
    drive_selection(h,v);
    EnableWindow(GetDlgItem(h,Up),path.has_relative_path());
    EnableWindow(GetDlgItem(h,Back),!v.history.empty());
    for(int id:{Folders,Files}){
        SendDlgItemMessageW(h,id,WM_SETREDRAW,FALSE,0);
        SendDlgItemMessageW(h,id,LB_RESETCONTENT,0,0);
    }
    bool incomplete=false;
    if(search!=INVALID_HANDLE_VALUE){
        do{
            const wchar_t *name=data.cFileName;
            if(!available(data.dwFileAttributes) || !wcscmp(name,L".") || !wcscmp(name,L".."))continue;
            bool folder=(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
            if(!folder && !PathMatchSpecW(name,v.pattern))continue;
            if(SendDlgItemMessageW(h,folder?Folders:Files,LB_ADDSTRING,0,(LPARAM)name)<0){
                incomplete=true;break;
            }
        }while(FindNextFileW(search,&data));
        if(GetLastError()!=ERROR_NO_MORE_FILES)incomplete=true;
        FindClose(search);
    }
    for(int id:{Folders,Files}){
        SendDlgItemMessageW(h,id,WM_SETREDRAW,TRUE,0);
        InvalidateRect(GetDlgItem(h,id),nullptr,TRUE);
    }
    note(h,incomplete?L"Some entries could not be listed.":L"Double-click a folder or file. You can also paste a full local path.");
    return true;
}
static void choose(HWND h,View &v,const fs::path &path){
    if(!local(path)){
        note(h,L"Choose a local file or USB drive. Network paths and links are blocked.");return;
    }
    DWORD attr=GetFileAttributesW(path.c_str());
    if(!available(attr)){note(h,L"File or folder unavailable.");return;}
    if(attr&FILE_ATTRIBUTE_DIRECTORY){navigate(h,v,path);return;}
    if(!PathMatchSpecW(path.filename().c_str(),v.pattern)){
        note(h,L"Choose one of the listed file types.");return;
    }
    if(path.native().size()>=v.ofn->nMaxFile){note(h,L"The full path is too long.");return;}
    wcscpy(v.ofn->lpstrFile,path.c_str());
    EndDialog(h,IDOK);
}
static INT_PTR handle(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    auto v=(View*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        v=(View*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);
        theme_dialog(h);
        if(v->ofn->lpstrTitle)SetWindowTextW(h,v->ofn->lpstrTitle);
        SetDlgItemTextW(h,Filter,v->pattern);
        SendDlgItemMessageW(h,Entry,EM_SETLIMITTEXT,32767,0);
        DWORD drives=GetLogicalDrives();
        for(int i=0;i<26;i++)if(drives&(1u<<i)){
            wchar_t root[]={wchar_t(L'A'+i),L':',L'\\',0};
            if(local(root))SendDlgItemMessageW(h,Drives,CB_ADDSTRING,0,(LPARAM)root);
        }
        fs::path initial=v->ofn->lpstrFile;
        if(!local(initial) || !navigate(h,*v,initial.parent_path())){
            if(!navigate(h,*v,shortcut(Desktop)) && !navigate(h,*v,shortcut(Downloads)))
                note(h,L"Choose a local drive or enter a local folder below.");
        }
        if(!initial.empty())SetDlgItemTextW(h,Entry,initial.c_str());
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    if(!v || msg!=WM_COMMAND)return FALSE;
    int id=LOWORD(wp),code=HIWORD(wp);
    if(id==Drives && code==CBN_SELCHANGE){
        wchar_t root[4]={};
        if(GetDlgItemTextW(h,Drives,root,4)!=3 || !navigate(h,*v,root))drive_selection(h,*v);
    }else if(id==Desktop || id==Downloads || id==Music)navigate(h,*v,shortcut(id));
    else if(id==Up)navigate(h,*v,v->current.parent_path());
    else if(id==Back){
        if(!v->history.empty()){
            auto last=v->history.back();v->history.pop_back();
            navigate(h,*v,last,false);
            EnableWindow(GetDlgItem(h,Back),!v->history.empty());
        }
    }else if((id==Folders || id==Files) && (code==LBN_SELCHANGE || code==LBN_DBLCLK)){
        auto row=SendDlgItemMessageW(h,id,LB_GETCURSEL,0,0);
        if(row==LB_ERR)return TRUE;
        auto len=SendDlgItemMessageW(h,id,LB_GETTEXTLEN,row,0);
        if(len<=0 || len>=MAX_PATH)return TRUE;
        wchar_t name[MAX_PATH];
        if(SendDlgItemMessageW(h,id,LB_GETTEXT,row,(LPARAM)name)==LB_ERR)return TRUE;
        auto path=v->current/name;
        SendDlgItemMessageW(h,id==Files?Folders:Files,LB_SETCURSEL,-1,0);
        SetDlgItemTextW(h,Entry,path.c_str());
        if(code==LBN_DBLCLK)choose(h,*v,path);
    }else if(id==IDOK){
        wchar_t path[MAX_PATH];
        if(GetWindowTextLengthW(GetDlgItem(h,Entry))>=MAX_PATH){note(h,L"The full path is too long.");return TRUE;}
        GetDlgItemTextW(h,Entry,path,MAX_PATH);
        choose(h,*v,path);
    }else return FALSE;
    return TRUE;
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    try{return handle(h,msg,wp,lp);}
    catch(...){EndDialog(h,IDCANCEL);return TRUE;}
}
}
extern "C" BOOL shield_local_open(OPENFILENAMEW *ofn){
    if(!ofn->lpstrFilter || !ofn->lpstrFile || !ofn->nMaxFile)return FALSE;
    shield_local_picker::View view{ofn,ofn->lpstrFilter+wcslen(ofn->lpstrFilter)+1,{},{}};
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5780),ofn->hwndOwner,
                           shield_local_picker::dialog,(LPARAM)&view)==IDOK;
}
