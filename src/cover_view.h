/* SPDX-License-Identifier: GPL-3.0-or-later */
HBITMAP load_cover(const wchar_t *,uint64_t,unsigned);
HBITMAP nav_cover(const wchar_t *,const char *);
typedef struct {LONG refs;Roulette *r;int index;HBITMAP bitmap;} CoverRequest;
static CoverRequest *request;
static HANDLE cover_thread;
static HBITMAP cover_bitmap;
static void release_cover(CoverRequest *c){
    if(c && InterlockedDecrement(&c->refs)==0){
        if(c->bitmap)DeleteObject(c->bitmap);
        roulette_free(c->r);free(c);
    }
}
static DWORD WINAPI cover_worker(void *ctx){
    CoverRequest *c=ctx;
    uint64_t offset;unsigned bytes;
    const wchar_t *sample=roulette_art(c->r,c->index,&offset,&bytes);
    const wchar_t *server=roulette_server(c->r,c->index);
    c->bitmap=*server?nav_cover(server,roulette_album_id(c->r,c->index)):load_cover(sample,offset,bytes);release_cover(c);return 0;
}
static void reset_cover(HWND d){
    KillTimer(d,2);
    if(cover_thread){CloseHandle(cover_thread);cover_thread=NULL;}
    release_cover(request);request=NULL;
    if(cover_bitmap){DeleteObject(cover_bitmap);cover_bitmap=NULL;}
}
static void show_cover(HWND d){
    if(cover_bitmap){DeleteObject(cover_bitmap);cover_bitmap=NULL;}
    InvalidateRect(GetDlgItem(d,2007),NULL,TRUE);
    if(picked<0 || cover_thread)return;
    request=calloc(1,sizeof(*request));if(!request)return;
    request->refs=2;request->index=picked;request->r=catalog;roulette_retain(catalog);
    cover_thread=CreateThread(NULL,0,cover_worker,request,0,NULL);
    if(!cover_thread){release_cover(request);release_cover(request);request=NULL;return;}
    SetTimer(d,2,80,NULL);
}
static void poll_cover(HWND d){
    if(!cover_thread || WaitForSingleObject(cover_thread,0)!=WAIT_OBJECT_0)return;
    BOOL current=picked==request->index;
    if(current){cover_bitmap=request->bitmap;request->bitmap=NULL;}
    CloseHandle(cover_thread);cover_thread=NULL;release_cover(request);request=NULL;KillTimer(d,2);
    if(!current)show_cover(d);
    InvalidateRect(GetDlgItem(d,2007),NULL,TRUE);
}
static void paint_cover(DRAWITEMSTRUCT *item){
    RECT r=item->rcItem;FillRect(item->hDC,&r,dark);
    if(!cover_bitmap){
        SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,RGB(211,187,161));
        DrawTextW(item->hDC,cover_thread?L"Loading cover…":L"No cover",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        return;
    }
    int size=min(r.right-r.left,r.bottom-r.top);
    HDC mem=CreateCompatibleDC(item->hDC);
    HGDIOBJ old=SelectObject(mem,cover_bitmap);
    SetStretchBltMode(item->hDC,HALFTONE);SetBrushOrgEx(item->hDC,0,0,NULL);
    StretchBlt(item->hDC,r.left+(r.right-r.left-size)/2,r.top+(r.bottom-r.top-size)/2,size,size,mem,0,0,256,256,SRCCOPY);
    SelectObject(mem,old);DeleteDC(mem);
}
