// SPDX-License-Identifier: GPL-3.0-or-later
#include <bcrypt.h>
extern void find_library_artist(HWND,const wchar_t*);
extern bool now_remote_album(const wchar_t*,bool);

extern bool metadata_open(HWND,bool,const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*);
extern int metadata_key(MSG*);

enum NowAction { COPY_TITLE=1,COPY_INFO,FAV_ADD,FAV_REMOVE,SHOW_FILE,COPY_ARTIST,FIND_ARTIST,
                 COPY_ALBUM,OPEN_ALBUM,SHOW_FOLDER,ARTIST_INFO,ALBUM_INFO };
static const wchar_t *const action_labels[]={L"",L"Copy track title",L"Copy complete track information",
    L"Add to favourites",L"Remove from favourites",L"Show file in Windows Explorer",
    L"Copy artist name",L"Find more by this artist",L"Copy album name",L"Open album in library",
    L"Show album folder in Windows Explorer",L"Artist Information",L"Album Information"};
static const wchar_t favourite_key[]=L"Software\\MANTRA\\TrackFavourites";

static BOOL draw_now_item(HWND owner,UINT msg,LPARAM lp){
    MEASUREITEMSTRUCT *m=(MEASUREITEMSTRUCT*)lp;
    DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
    UINT id=msg==WM_MEASUREITEM?m->itemID:d->itemID;
    if(m->CtlType!=ODT_MENU || id<COPY_TITLE || id>ALBUM_INFO)return FALSE;
    HDC dc=msg==WM_MEASUREITEM?GetDC(owner):d->hDC;
    int saved=SaveDC(dc);
    SelectObject(dc,text_font?text_font:font);
    const wchar_t *label=action_labels[id];
    if(msg==WM_MEASUREITEM){
        SIZE size={0};GetTextExtentPoint32W(dc,label,(int)wcslen(label),&size);
        m->itemWidth=size.cx+24;m->itemHeight=size.cy+10;
    }else{
        RECT r=d->rcItem;
        face_rect(dc,r,(d->itemState&ODS_SELECTED)?SKIN_ACTIVE:SKIN_PANEL);
        SetTextColor(dc,SKIN_INK);SetBkMode(dc,TRANSPARENT);r.left+=12;
        DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    }
    RestoreDC(dc,saved);if(msg==WM_MEASUREITEM)ReleaseDC(owner,dc);
    return TRUE;
}

static BOOL copy_now_text(HWND owner,const wchar_t *text){
    SIZE_T bytes=(wcslen(text)+1)*sizeof(*text);
    HGLOBAL data=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if(!data)return FALSE;
    void *p=GlobalLock(data);
    if(p){
        memcpy(p,text,bytes);GlobalUnlock(data);
        if(OpenClipboard(owner)){
            BOOL ok=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,data);
            CloseClipboard();if(ok)return TRUE;
        }
    }
    GlobalFree(data);return FALSE;
}

/* Remote identity ends before the human-readable filename. */
static BOOL favourite_id(const wchar_t *path,wchar_t id[65]){
    size_t n=wcslen(path);
    if(!wcsncmp(path,L"nav://",6)){
        const wchar_t *leaf=wcschr(path,L'\\');if(!leaf)return FALSE;
        n=(size_t)(leaf-path);
    }
    BYTE hash[32];BCRYPT_ALG_HANDLE alg=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)return FALSE;
    NTSTATUS rc=BCryptHash(alg,NULL,0,(PUCHAR)path,(ULONG)(n*sizeof(*path)),hash,sizeof(hash));
    BCryptCloseAlgorithmProvider(alg,0);
    if(rc<0)return FALSE;
    for(unsigned i=0;i<32;++i)swprintf(id+2*i,3,L"%02x",(unsigned)hash[i]);
    return TRUE;
}

static BOOL local_track(const wchar_t *path){
    if(!shield_plain_local(path))return FALSE;
    DWORD attr=GetFileAttributesW(path);
    return attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY);
}
static BOOL show_in_explorer(const wchar_t *file,const wchar_t *folder,BOOL select_file){
    if(!local_track(file) || !shield_plain_local(folder))return FALSE;
    PIDLIST_ABSOLUTE dir=NULL,item=NULL;
    HRESULT hr=SHParseDisplayName(folder,NULL,&dir,0,NULL);
    if(SUCCEEDED(hr) && select_file)hr=SHParseDisplayName(file,NULL,&item,0,NULL);
    if(SUCCEEDED(hr)){
        PCUITEMID_CHILD leaf=item?ILFindLastID(item):NULL;
        hr=SHOpenFolderAndSelectItems(dir,item?1:0,item?&leaf:NULL,0);
    }
    CoTaskMemFree(item);CoTaskMemFree(dir);return SUCCEEDED(hr);
}
static BOOL library_contains(const wchar_t *folder){
    for(HTREEITEM h=TreeView_GetRoot(albums);h;h=TreeView_GetNextSibling(albums,h)){
        const wchar_t *root=folder_path(h);
        if(root && contains_folder(root,folder))return TRUE;
    }
    return FALSE;
}
static void add_now_item(HMENU menu,enum NowAction id){
    MENUITEMINFOW item={sizeof(item)};
    item.fMask=MIIM_FTYPE|MIIM_ID|MIIM_STRING;
    item.fType=MFT_OWNERDRAW;item.wID=id;item.dwTypeData=(LPWSTR)action_labels[id];
    InsertMenuItemW(menu,GetMenuItemCount(menu),TRUE,&item);
}
// Route a standard menu command through the same pinned selection as a click.
// Only accept enabled information commands in the currently open popup.
static HMENU active_now_menu;
static UINT now_command;
static BOOL now_menu_command(WPARAM wp,LPARAM lp){
    if(!active_now_menu || lp || (wp!=ARTIST_INFO && wp!=ALBUM_INFO))return FALSE;
    if(GetMenuState(active_now_menu,(UINT)wp,MF_BYCOMMAND)&(MF_DISABLED|MF_GRAYED))return FALSE;
    if(!EndMenu())return FALSE;
    now_command=(UINT)wp;
    return TRUE;
}
static void now_menu(HWND owner,POINT screen){
    if(active_now_menu)return;
    POINT pt=screen;ScreenToClient(owner,&pt);
    RECT client;GetClientRect(owner,&client);
    enum NowField field=NOW_NONE;
    for(int i=NOW_TITLE;i<=NOW_ALBUM;++i){
        RECT row=now_row(client,(enum NowField)i);
        if(PtInRect(&row,pt))field=(enum NowField)i;
    }
    if(!*display_path || field==NOW_NONE)return;
    const wchar_t *label=field==NOW_TITLE?display_title:field==NOW_ARTIST?display_artist:display_album;
    if(!*label)return;
    wchar_t *path=_wcsdup(display_path),*folder=_wcsdup(display_path),*value=_wcsdup(label);
    wchar_t *info=calloc(wcslen(display_title)+wcslen(display_artist)+wcslen(display_album)+48,sizeof(wchar_t));
    // The popup runs a nested message loop. Playback may advance before selection.
    wchar_t *artist=_wcsdup(display_artist),*album=_wcsdup(display_album),*title=_wcsdup(display_title);
    HMENU menu=CreatePopupMenu();
    if(!artist || !album || !title || !menu || !path || !folder || !value || !info)goto done;
    BOOL remote=!wcsncmp(path,L"nav://",6);
    BOOL local=field!=NOW_ARTIST && local_track(path);
    wchar_t *slash=wcsrchr(folder,L'\\');
    if(slash){if(slash==folder+2)++slash;*slash=0;}else *folder=0;
    wchar_t id[65];
    if(field==NOW_TITLE){
        if(copyable_label(value))add_now_item(menu,COPY_TITLE);
        const wchar_t *names[]={L"Title: ",L"Artist: ",L"Album: "};
        const wchar_t *values[]={display_title,display_artist,display_album};
        for(int i=0;i<3;++i)if(copyable_label(values[i])){
            if(*info)wcscat(info,L"\r\n");
            wcscat(info,names[i]);wcscat(info,values[i]);
        }
        if(*info)add_now_item(menu,COPY_INFO);
        if(favourite_id(path,id)){
            DWORD flag=0,size=sizeof(flag);
            LONG rc=RegGetValueW(HKEY_CURRENT_USER,favourite_key,id,RRF_RT_REG_DWORD,NULL,&flag,&size);
            if(!rc || rc==ERROR_FILE_NOT_FOUND || rc==ERROR_PATH_NOT_FOUND)
                add_now_item(menu,flag?FAV_REMOVE:FAV_ADD);
        }
        if(local)add_now_item(menu,SHOW_FILE);
        // Missing album tags leave no album label to right-click.
        if(local && !*album)add_now_item(menu,ALBUM_INFO);
    }else if(field==NOW_ARTIST){
        if(copyable_label(value))add_now_item(menu,COPY_ARTIST);
        add_now_item(menu,FIND_ARTIST);
        if(copyable_label(value))add_now_item(menu,ARTIST_INFO);
    }else{
        if(copyable_label(value))add_now_item(menu,COPY_ALBUM);
        if(remote?now_remote_album(path,false):(*folder && library_contains(folder)))add_now_item(menu,OPEN_ALBUM);
        if(local)add_now_item(menu,SHOW_FOLDER);
        if(copyable_label(value))add_now_item(menu,ALBUM_INFO);
    }
    if(!GetMenuItemCount(menu))goto done;
    active_now_menu=menu;now_command=0;
    UINT action=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,screen.x,screen.y,owner,NULL);
    active_now_menu=NULL;
    if(!action)action=now_command;
    if(!action)goto done;
    BOOL ok=TRUE;
    switch(action){
    case COPY_TITLE:case COPY_ARTIST:case COPY_ALBUM:ok=copy_now_text(owner,value);break;
    case COPY_INFO:ok=copy_now_text(owner,info);break;
    case FAV_ADD:{
        DWORD on=1;
        ok=!RegSetKeyValueW(HKEY_CURRENT_USER,favourite_key,id,REG_DWORD,&on,sizeof(on));break;
    }
    case FAV_REMOVE:ok=!RegDeleteKeyValueW(HKEY_CURRENT_USER,favourite_key,id);break;
    case SHOW_FILE:case SHOW_FOLDER:ok=show_in_explorer(path,folder,action==SHOW_FILE);break;
    case ARTIST_INFO:case ALBUM_INFO:
        ok=metadata_open(win,action==ARTIST_INFO,path,artist,album,title);break;
    case FIND_ARTIST:find_library_artist(win,value);break;
    case OPEN_ALBUM:{
        if(remote)ok=now_remote_album(path,true);
        else{
            HTREEITEM item=album_node(folder);
            ok=item!=NULL;
            if(item){TreeView_SelectItem(albums,item);TreeView_EnsureVisible(albums,item);}
        }
        if(ok){HWND target=GetParent(albums);if(IsIconic(target))ShowWindow(target,SW_RESTORE);
            SetForegroundWindow(target);SetFocus(albums);}
        break;
    }
    }
    if(!ok)status(L"That now-playing action is unavailable.");
done:
    if(menu)DestroyMenu(menu);
    free(path);free(folder);free(value);free(info);free(artist);free(album);free(title);
}
