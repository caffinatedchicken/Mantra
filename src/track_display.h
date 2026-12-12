// SPDX-License-Identifier: GPL-3.0-or-later
extern void rabbit_player_artist(const wchar_t*);
static wchar_t display_artist[512],display_album[512],display_title[32768];
extern void nav_describe_track(const wchar_t*,wchar_t*,wchar_t*,wchar_t*);
static wchar_t display_path[32768];
static struct {wchar_t path[32768],artist[512],album[512],title[512];} lookup_job;
static HANDLE lookup_thread;
static BOOL display_pending;
static DWORD WINAPI lookup_track(void *unused){
    HANDLE lease=NULL;
    if(!wcsncmp(lookup_job.path,L"nav://",6)){
        HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
        if(SUCCEEDED(hr)){
            nav_describe_track(lookup_job.path,lookup_job.artist,lookup_job.album,lookup_job.title);
            CoUninitialize();
        }
    }else if(native_file_access(lookup_job.path,&lease)){
        AlbumTags t={0};drflac *f=drflac_open_file_with_metadata_w(lookup_job.path,album_tags,&t,NULL);
        if(f){
            drflac_close(f);
            MultiByteToWideChar(CP_UTF8,0,*t.track_artist?t.track_artist:t.artist,-1,lookup_job.artist,512);
            MultiByteToWideChar(CP_UTF8,0,t.album,-1,lookup_job.album,512);
            MultiByteToWideChar(CP_UTF8,0,t.title,-1,lookup_job.title,512);
        }
    }
    if(lease)CloseHandle(lease);
    return 0;
}
static void poll_track_display(void){
    if(lookup_thread){
        if(WaitForSingleObject(lookup_thread,0)!=WAIT_OBJECT_0)return;
        CloseHandle(lookup_thread);lookup_thread=NULL;
        if(!wcscmp(display_path,lookup_job.path)){
            wcscpy(display_artist,lookup_job.artist);wcscpy(display_album,lookup_job.album);
            if(*lookup_job.title){wcscpy(display_title,lookup_job.title);display_title[caption_length(display_title)]=0;}
            rabbit_player_artist(display_artist);
            InvalidateRect(front_plate,NULL,FALSE);
        }
    }
    if(display_pending){
        display_pending=FALSE;memset(&lookup_job,0,sizeof(lookup_job));wcscpy(lookup_job.path,display_path);
        lookup_thread=CreateThread(NULL,0,lookup_track,NULL,0,NULL);
    }
}
static void display_track(const wchar_t *path){
    if(!wcscmp(path,display_path))return;
    wcscpy(display_path,path);display_artist[0]=display_album[0]=0;
    wcscpy(display_title,track_caption(path));display_title[caption_length(display_title)]=0;display_pending=TRUE;InvalidateRect(front_plate,NULL,FALSE);poll_track_display();
}
