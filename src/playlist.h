/* SPDX-License-Identifier: GPL-3.0-or-later */
static const wchar_t queue_key[]=L"Software\\MANTRA\\Phase1";
typedef struct {unsigned id;int scanned,medium;unsigned bits,rate;wchar_t path[];} QueueEntry;
static unsigned queue_serial;
static QueueEntry *queue_entry(int row) {
    LRESULT value=SendMessageW(playlist,LB_GETITEMDATA,row,0);
    return value==LB_ERR ? NULL : (QueueEntry*)value;
}
static const wchar_t *queue_path(int row){QueueEntry *e=queue_entry(row);return e?e->path:NULL;}
static int append_path(const wchar_t *path) {
    const wchar_t *name=wcsrchr(path,L'\\');
    QueueEntry *copy=calloc(1,sizeof(*copy)+(wcslen(path)+1)*sizeof(wchar_t));
    if(!copy)return 0;
    copy->id=++queue_serial;wcscpy(copy->path,path);
    int row=(int)SendMessageW(playlist,LB_ADDSTRING,0,(LPARAM)(name?name+1:path));
    if(row<0){free(copy);return 0;}
    SendMessageW(playlist,LB_SETITEMDATA,row,(LPARAM)copy);
    if(!row)SendMessageW(playlist,LB_SETCURSEL,0,0);
    return 1;
}
static int delete_queue_entry(int row){
    QueueEntry *entry=queue_entry(row);
    if(!entry)return LB_ERR;
    int remaining=(int)SendMessageW(playlist,LB_DELETESTRING,row,0);
    if(remaining!=LB_ERR)free(entry);
    return remaining;
}
static void free_playlist(void) {
    int count=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
    for(int i=0;i<count;i++)free(queue_entry(i));
    SendMessageW(playlist,LB_RESETCONTENT,0,0);
}
static void save_playlist(void) {
    int count=(int)SendMessageW(playlist,LB_GETCOUNT,0,0);
    size_t chars=2;
    for(int i=0;i<count;i++)chars+=wcslen(queue_path(i))+1;
    if(chars>MAXDWORD/sizeof(wchar_t))return;
    wchar_t *data=calloc(chars,sizeof(*data));
    if(!data){status(L"Playlist could not be saved.");return;}
    wchar_t *out=data;
    for(int i=0;i<count;i++){const wchar_t *p=queue_path(i);wcscpy(out,p);out+=wcslen(p)+1;}
    LONG rc=RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"Playlist",REG_MULTI_SZ,data,(DWORD)(chars*sizeof(*data)));
    free(data);
    if(rc!=ERROR_SUCCESS)status(L"Playlist could not be saved.");
}
static void restore_playlist(void) {
    DWORD bytes=0;
    if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"Playlist",RRF_RT_REG_MULTI_SZ,NULL,NULL,&bytes)!=ERROR_SUCCESS)return;
    wchar_t *data=calloc((size_t)bytes/sizeof(*data)+2,sizeof(*data));
    if(!data)return;
    if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"Playlist",RRF_RT_REG_MULTI_SZ,NULL,data,&bytes)==ERROR_SUCCESS)
        for(wchar_t *p=data;*p;p+=wcslen(p)+1)if(wcslen(p)<32768)append_path(p);
    free(data);
}
