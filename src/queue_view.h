/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "source_hint.h"
/* Only inspect visible rows. Each worker owns its path even if a row disappears. */
typedef struct {unsigned id;int row,medium;unsigned bits,rate;wchar_t path[32768];} QueueInfo;
extern bool nav_quality(const wchar_t*,unsigned*,unsigned*,int*);
static wchar_t last_nav_selection[32768];
static QueueInfo info;
static HANDLE info_thread;
static DWORD WINAPI read_queue_info(void *unused){
    HANDLE lease=NULL;
    if(!wcsncmp(info.path,L"nav://",6)){nav_quality(info.path,&info.bits,&info.rate,&info.medium);return 0;}
    if(!native_file_access(info.path,&lease))return 0;
    AlbumTags tags={0};
    drflac *f=drflac_open_file_with_metadata_w(info.path,album_tags,&tags,NULL);
    if(f){info.bits=f->bitsPerSample;info.rate=f->sampleRate;drflac_close(f);}
    if(lease)CloseHandle(lease);
    wchar_t media[512]=L"";
    MultiByteToWideChar(CP_UTF8,0,tags.medium,-1,media,512);
    info.medium=medium_words(media);
    if(!info.medium && !tags.medium[0]){
        wchar_t *slash=wcsrchr(info.path,L'\\');
        if(slash){*slash=0;info.medium=medium_words(info.path);}
    }
    return 0;
}
static void refresh_queue_info(void){
    if(info_thread){
        if(WaitForSingleObject(info_thread,0)!=WAIT_OBJECT_0)return;
        CloseHandle(info_thread);info_thread=NULL;
        if(info.row<0 && album_selection && !wcscmp(selected,info.path)){
            wchar_t selected_quality[100];
            if(mp3_path(info.path))wcscpy(selected_quality,L"Server · MP3 · lossy");
            else if(info.bits && info.rate)swprintf(selected_quality,100,L"Server · FLAC %u-bit / %g kHz%ls",info.bits,info.rate/1000.0,
                info.medium==SOURCE_VINYL?L" · Vinyl":info.medium==SOURCE_CD?L" · CD":info.bits==16 && info.rate==44100?L" · CD quality":L"");
            else wcscpy(selected_quality,L"Server · FLAC · resolution unavailable");
            SetWindowTextW(album_info,selected_quality);
        }
        QueueEntry *e=info.row<0?NULL:queue_entry(info.row);
        if(e && e->id==info.id){
            e->medium=info.medium;e->bits=info.bits;e->rate=info.rate;e->scanned=1;
            RECT row;if(SendMessageW(playlist,LB_GETITEMRECT,info.row,(LPARAM)&row)!=LB_ERR)
                InvalidateRect(playlist,&row,FALSE);
        }
    }
    if(album_selection && !wcsncmp(selected,L"nav://",6)){
        if(wcscmp(last_nav_selection,selected)){
            info=(QueueInfo){.row=-1};wcscpy(info.path,selected);
            info_thread=CreateThread(NULL,0,read_queue_info,NULL,0,NULL);
            if(info_thread)wcscpy(last_nav_selection,selected);return;
        }
    }else last_nav_selection[0]=0;
    RECT r;GetClientRect(playlist,&r);
    int first=(int)SendMessageW(playlist,LB_GETTOPINDEX,0,0);
    int height=(int)SendMessageW(playlist,LB_GETITEMHEIGHT,0,0);
    if(height<=0 || first<0)return;
    for(int i=first;i<=first+r.bottom/height+1;i++){
        QueueEntry *e=queue_entry(i);if(!e)return;
        if(e->scanned)continue;
        info=(QueueInfo){.id=e->id,.row=i};wcscpy(info.path,e->path);
        info_thread=CreateThread(NULL,0,read_queue_info,NULL,0,NULL);return;
    }
}
static void fill_ellipse(HDC dc,COLORREF color,int x,int y,int diameter){
    SetDCBrushColor(dc,color);Ellipse(dc,x,y,x+diameter,y+diameter);
}
static void draw_queue_entry(DRAWITEMSTRUCT *d){
    RECT r=d->rcItem;HDC dc=d->hDC;int saved=SaveDC(dc);
    BOOL active=d->itemState&ODS_SELECTED;
    HBRUSH brush=GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc,active?SKIN_ACTIVE:SKIN_PANEL);FillRect(dc,&r,brush);
    QueueEntry *e=d->itemID==(UINT)-1?NULL:queue_entry((int)d->itemID);
    if(e){
        int x=r.left+4,y=(r.top+r.bottom-16)/2;
        SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,brush);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,SKIN_INK);
        if(e->bits){
            fill_ellipse(dc,e->bits<=16?RGB(200,215,222):RGB(153,134,122),x,y,16);
            if(e->bits>16)fill_ellipse(dc,RGB(28,25,24),x+1,y+1,14);
            fill_ellipse(dc,e->bits<=16?RGB(125,151,162):RGB(202,134,85),x+4,y+4,8);
            fill_ellipse(dc,RGB(47,43,40),x+6,y+6,4);
        }else{RECT note={x,y-2,x+18,y+19};DrawTextW(dc,L"♪",1,&note,DT_CENTER|DT_SINGLELINE);}
        const wchar_t *name=track_caption(e->path);r.left+=26;
        if(e->rate && !mp3_path(e->path)){
            wchar_t quality[72],rate[24];
            swprintf(rate,24,L"%g",(double)e->rate/1000);
            swprintf(quality,72,L"%u/%ls%ls%ls",e->bits,rate,
                e->medium==SOURCE_CD?L" · CD":e->medium==SOURCE_VINYL?L" · Vinyl":L"",
                e->bits==16 && e->rate==44100?L" · CD quality":e->bits>16 && e->rate>48000?L" · Hi-res":L"");
            SIZE size;GetTextExtentPoint32W(dc,quality,(int)wcslen(quality),&size);
            if(r.right-r.left<=size.cx+55){
                swprintf(quality,72,L"%u/%ls",e->bits,rate);
                GetTextExtentPoint32W(dc,quality,(int)wcslen(quality),&size);
            }
            if(r.right-r.left>size.cx+22){
                RECT badge=r;badge.right-=5;badge.left=badge.right-size.cx;
                DrawTextW(dc,quality,-1,&badge,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
                r.right=badge.left-6;
            }
        }
        if(mp3_path(e->path)){
            RECT badge=r;badge.right-=4;badge.left=badge.right-38;
            DrawTextW(dc,L"MP3",3,&badge,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);r.right=badge.left-4;
        }
        DrawTextW(dc,name,(int)caption_length(name),&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    }
    if(d->itemState&ODS_FOCUS)DrawFocusRect(dc,&d->rcItem);
    RestoreDC(dc,saved);
}

static void draw_track_row(DRAWITEMSTRUCT *d){
    RECT r=d->rcItem;
    int state=SaveDC(d->hDC);
    face_rect(d->hDC,r,d->itemState&ODS_SELECTED?SKIN_ACTIVE:SKIN_PANEL);
    if(d->itemID!=(UINT)-1){
        LRESULT length=SendMessageW(d->hwndItem,LB_GETTEXTLEN,d->itemID,0);
        if(length>=0 && length<65536){
            wchar_t *label=malloc(((size_t)length+1)*sizeof(*label));
            if(label && SendMessageW(d->hwndItem,LB_GETTEXT,d->itemID,(LPARAM)label)!=LB_ERR){
                r.left+=4;SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,SKIN_INK);
                DrawTextW(d->hDC,label,(int)caption_length(label),&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
            }
            free(label);
        }
    }
    if(d->itemState&ODS_FOCUS)DrawFocusRect(d->hDC,&d->rcItem);
    RestoreDC(d->hDC,state);
}
