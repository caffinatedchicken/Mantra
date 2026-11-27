/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "source_hint.h"
/* Only inspect visible rows. Each worker owns its path even if a row disappears. */
typedef struct {unsigned id;int row,medium;unsigned bits,rate;wchar_t path[32768];} QueueInfo;
static QueueInfo info;
static HANDLE info_thread;
static DWORD WINAPI read_queue_info(void *unused){
    if(!wcsncmp(info.path,L"nav://",6))return 0;
    AlbumTags tags={0};
    drflac *f=drflac_open_file_with_metadata_w(info.path,album_tags,&tags,NULL);
    if(f){info.bits=f->bitsPerSample;info.rate=f->sampleRate;drflac_close(f);}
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
        QueueEntry *e=queue_entry(info.row);
        if(e && e->id==info.id){
            e->medium=info.medium;e->bits=info.bits;e->rate=info.rate;e->scanned=1;
            RECT row;if(SendMessageW(playlist,LB_GETITEMRECT,info.row,(LPARAM)&row)!=LB_ERR)
                InvalidateRect(playlist,&row,FALSE);
        }
    }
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
    SetDCBrushColor(dc,active?RGB(103,65,48):RGB(47,43,40));FillRect(dc,&r,brush);
    QueueEntry *e=d->itemID==(UINT)-1?NULL:queue_entry((int)d->itemID);
    if(e){
        int x=r.left+4,y=(r.top+r.bottom-16)/2;
        SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,brush);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(246,225,200));
        if(e->bits){
            fill_ellipse(dc,e->bits<=16?RGB(200,215,222):RGB(153,134,122),x,y,16);
            if(e->bits>16)fill_ellipse(dc,RGB(28,25,24),x+1,y+1,14);
            fill_ellipse(dc,e->bits<=16?RGB(125,151,162):RGB(202,134,85),x+4,y+4,8);
            fill_ellipse(dc,RGB(47,43,40),x+6,y+6,4);
        }else{RECT note={x,y-2,x+18,y+19};DrawTextW(dc,L"♪",1,&note,DT_CENTER|DT_SINGLELINE);}
        const wchar_t *name=wcsrchr(e->path,L'\\');r.left+=26;
        if(e->rate){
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
        DrawTextW(dc,name?name+1:e->path,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    }
    if(d->itemState&ODS_FOCUS)DrawFocusRect(dc,&d->rcItem);
    RestoreDC(dc,saved);
}
