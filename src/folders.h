/* SPDX-License-Identifier: GPL-3.0-or-later */
static wchar_t *folder_join(const wchar_t *folder,const wchar_t *name) {
    size_t n=wcslen(folder), m=wcslen(name);
    int sep=n && folder[n-1]!=L'\\';
    if(n+m+sep>=32768)return NULL;
    wchar_t *out=malloc((n+m+sep+1)*sizeof(*out));
    if(out){
        wmemcpy(out,folder,n);
        if(sep)out[n++]=L'\\';
        wcscpy(out+n,name);
    }
    return out;
}

static const wchar_t *folder_path(HTREEITEM item) {
    TVITEMW node={0};node.mask=TVIF_PARAM;node.hItem=item;
    return item && TreeView_GetItem(albums,&node) ? (const wchar_t*)node.lParam : NULL;
}

static HTREEITEM insert_folder(HTREEITEM parent,const wchar_t *label,const wchar_t *path) {
    wchar_t *copy=_wcsdup(path);
    if(!copy)return NULL;
    TVINSERTSTRUCTW node={0};
    node.hParent=parent;node.hInsertAfter=TVI_SORT;
    node.item.mask=TVIF_TEXT|TVIF_PARAM|TVIF_CHILDREN;
    node.item.pszText=(wchar_t*)label;node.item.lParam=(LPARAM)copy;node.item.cChildren=1;
    HTREEITEM item=TreeView_InsertItem(albums,&node);
    if(!item)free(copy);
    return item;
}

static void expand_folder(HTREEITEM parent) {
    if(TreeView_GetChild(albums,parent))return;
    const wchar_t *path=folder_path(parent);
    if(!path)return;
    HANDLE lease=NULL;
    if(!native_file_access(path,&lease)){
        uintptr_t list=0;
        if(open_share(path,win,1,1,&list)){status(L"Protected share unavailable.");return;}
        wchar_t name[MAX_PATH];int directory;
        while(ShieldNext(list,name,MAX_PATH,&directory)>0){
            if(!directory || !wcscmp(name,L".") || !wcscmp(name,L".."))continue;
            wchar_t *child=folder_join(path,name);
            if(child){insert_folder(parent,name,child);free(child);}
        }
        ShieldClose(list);return;
    }
    wchar_t *pattern=folder_join(path,L"*");
    if(!pattern){if(lease)CloseHandle(lease);return;}
    WIN32_FIND_DATAW ent;
    HANDLE h=FindFirstFileW(pattern,&ent);
    free(pattern);
    if(h==INVALID_HANDLE_VALUE){if(lease)CloseHandle(lease);return;}
    do{
        if(!(ent.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ||
           (ent.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) ||
           !wcscmp(ent.cFileName,L".") || !wcscmp(ent.cFileName,L".."))continue;
        wchar_t *child=folder_join(path,ent.cFileName);
        if(child){insert_folder(parent,ent.cFileName,child);free(child);}
    }while(FindNextFileW(h,&ent));
    FindClose(h);if(lease)CloseHandle(lease);
    if(!TreeView_GetChild(albums,parent)){
        TVITEMW node={0};node.mask=TVIF_CHILDREN;node.hItem=parent;node.cChildren=0;
        TreeView_SetItem(albums,&node);
    }
}
