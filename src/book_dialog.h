// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book.h"
#include "book_store.h"
static HWND book_window;
static HANDLE book_thread;
static BookPlayer book;
static const unsigned book_rates[]={75,100,125,150,175,200},book_steps[]={0,10,15,30,60};
static BookMark marks[BOOK_MARKS];
static int mark_count;
static unsigned book_rate,book_skip,book_rewind;
static DWORD book_saved;
static ULONGLONG book_due;
static BOOL book_ready,book_save_failed,book_remembered,book_recall_failed;
static BookLast book_previous;
static WCHAR book_stream[80];
static BookSpan book_range;
static void book_label(HWND h,int id,const WCHAR *s){
    WCHAR old[200];
    GetDlgItemTextW(h,id,old,200);
    if(wcscmp(old,s))SetDlgItemTextW(h,id,s);
}
static void book_time(WCHAR *s,unsigned t){
    swprintf(s,24,L"%02u:%02u:%02u",t/3600,t/60%60,t%60);
}
static void book_enable(HWND h,int id,BOOL on){
    HWND control=GetDlgItem(h,id);
    if(!!IsWindowEnabled(control)!=!!on)EnableWindow(control,on);
}
static void book_seek(HWND,int,BOOL);
#include "story_dialog.h"
static void book_busy(HWND h,BOOL busy){
    book_enable(h,6133,!busy);book_enable(h,6135,FALSE);
    book_enable(h,6101,!busy);book_enable(h,6102,!busy);book_enable(h,6104,busy);
    if(!busy){
        book_enable(h,6136,FALSE);
        SetDlgItemTextW(h,6137,L"Open a book to edit its soundtrack.");
        book_ready=FALSE;book_enable(h,6103,TRUE);
        SetDlgItemTextW(h,6103,L"Play");
        const int disabled[]={6105,6106,6107,6108,6121,6123,6124,6128,6129,6130,6131,6132};
        for(unsigned i=0;i<ARRAYSIZE(disabled);i++)book_enable(h,disabled[i],FALSE);
    }
}
static void book_resume_hint(HWND h){
    if(book_thread || !book_previous.path[0])return;
    WCHAR path[MAX_PATH],t[24],text[100];
    GetDlgItemTextW(h,6101,path,MAX_PATH);
    if(wcscmp(path,book_previous.path)){
        book_label(h,6120,L"Press Play to open the selected book.");return;
    }
    unsigned at=book_resume(book_load_position(book_previous.identity),book_previous.duration,book_rewind);
    book_time(t,at/1000);
    swprintf(text,100,L"Last book  ·  Press Play to continue at %ls",t);
    book_label(h,6120,text);
}
static void book_checkpoint(unsigned at,int state,BOOL force){
    if(!book.stream[0] && !book_remembered && (state==BOOK_PLAYING || state==BOOK_FINISHED)){
        book_remembered=TRUE;
        book_recall_failed=!book_remember(book.path,book.identity,book.duration);
    }
    AcquireSRWLockShared(&book.lock);
    BOOL untouched=!book.duration || (book_saved==UINT32_MAX && book.revision==1 && at==book.target && state!=BOOK_FINISHED);
    ReleaseSRWLockShared(&book.lock);
    if(untouched)return;
    ULONGLONG now=GetTickCount64();
    if(!force && now<book_due)return;
    book_due=now+5000;
    if(state!=BOOK_FINISHED && book_saved==at/1000)return;
    book_save_failed=!book_save_position(book.identity,at,state==BOOK_FINISHED);
    if(!book_save_failed)book_saved=at/1000;
}
static void shelf_status(HWND h,int state,BOOL hold){
    static const WCHAR *const labels[]={
        L"Local playback",L"Checking Audiobookshelf…",L"Audiobookshelf  ·  Synced position",
        L"Offline  ·  Saved locally. Retry or check login.",
        L"Unlock Egg Vault to sync. Saved locally.",
        L"Changes on both devices. Choose a position.",
        L"Edition changed. Sync blocked. Check the link.",
        L"Finished on Audiobookshelf. Play to restart.",
        L"Sync storage failed. Local progress only.",
        L"Check duplicate or long bookmarks. Progress sync only.",
        L"Already open in another player. Local only."};
    book_label(h,6134,labels[state]);
    book_label(h,6135,state==SHELF_CONFLICT?L"Resolve…":L"Sync");
    book_enable(h,6135,book_thread && !hold && state!=SHELF_NONE && state!=SHELF_BUSY);
    book_enable(h,6103,!hold && state!=SHELF_CONFLICT);
    book_enable(h,6125,!book_thread || (!hold && state!=SHELF_CONFLICT && state!=SHELF_DONE));
}
static void book_stop(void){
    if(!book_thread)return;
    SetEvent(book.stop);
    WaitForSingleObject(book_thread,INFINITE);
    CloseHandle(book_thread);book_thread=NULL;
    CloseHandle(book.stop);CloseHandle(book.wake);CloseHandle(book.shelfEvent);
    KillTimer(book_window,1);
    book_checkpoint(book.position,book.state,TRUE);
    shelf_status(book_window,book.shelf,FALSE);
    book_busy(book_window,FALSE);
    story_close();
    world_end_book();
    SetDlgItemTextW(book_window,6120,book.failure?book.failure:book_save_failed?L"Stopped. Could not save progress.":
        book.state==BOOK_FINISHED?L"Finished  ·  Play again from the beginning.":L"Stopped");
}
static void book_marks(HWND h,int selected){
    HWND list=GetDlgItem(h,6130);
    SendMessageW(list,CB_RESETCONTENT,0,0);
    for(int i=0;i<mark_count;++i){
        WCHAR t[24],line[110];
        book_time(t,marks[i].ms/1000);
        swprintf(line,110,L"%ls   ·   %ls",t,marks[i].name);
        SendMessageW(list,CB_ADDSTRING,0,(LPARAM)line);
    }
    if(mark_count<=0)SendMessageW(list,CB_ADDSTRING,0,(LPARAM)(mark_count?L"Bookmarks unavailable":L"No bookmarks yet"));
    SendMessageW(list,CB_SETCURSEL,selected<mark_count?selected:0,0);
    for(int i=6128;i<=6129;i++)book_enable(h,i,mark_count>=0 && mark_count<BOOK_MARKS);
    for(int i=6130;i<=6132;i++)book_enable(h,i,mark_count>0);
}
static void book_edit_mark(HWND h,BOOL add){
    if(!book_ready || mark_count<0)return;
    int row=(int)SendDlgItemMessageW(h,6130,CB_GETCURSEL,0,0);
    if(add){
        if(mark_count>=BOOK_MARKS)return;
        AcquireSRWLockShared(&book.lock);
        unsigned at=book.position;
        ReleaseSRWLockShared(&book.lock);
        if(at>=book.duration)return;
        row=mark_count++;
        marks[row]=(BookMark){at};
        GetDlgItemTextW(h,6128,marks[row].name,BOOK_NAME);
        if(!marks[row].name[0])swprintf(marks[row].name,BOOK_NAME,L"Bookmark %d",row+1);
    }else{
        if(row<0 || row>=mark_count)return;
        --mark_count;
        memmove(marks+row,marks+row+1,(mark_count-row)*sizeof(*marks));
    }
    AcquireSRWLockExclusive(&book.markLock);
    AcquireSRWLockShared(&book.lock);
    BOOL stale=book.refreshMarks;
    ReleaseSRWLockShared(&book.lock);
    BOOL saved=!stale && book_save_marks(book.identity,marks,mark_count);
    ReleaseSRWLockExclusive(&book.markLock);
    if(!saved){
        mark_count=book_load_marks(book.identity,marks,book.duration);
        MessageBoxW(h,L"Could not save your bookmarks.",L"Storyteller",MB_OK|MB_ICONWARNING);
    }else if(add)SetDlgItemTextW(h,6128,L"");
    book_marks(h,row);
    if(saved)SetEvent(book.shelfEvent);
}
static void book_range_set(HWND bar,unsigned length){
    SendMessageW(bar,TBM_SETRANGEMAX,TRUE,length);
    SendMessageW(bar,TBM_SETLINESIZE,0,1000);
    SendMessageW(bar,TBM_SETPAGESIZE,0,max(1000,length/20));
}
static void book_populate(HWND h){
    HWND box=GetDlgItem(h,6108);
    for(unsigned i=0;i<book.count;i++){
        WCHAR t[24],line[200];
        book_time(t,book.chapter[i]/1000);
        swprintf(line,200,L"Chapter %u   ·   %ls%ls%ls",i+1,t,book.title[i][0]?L"   ·   ":L"",book.title[i]);
        SendMessageW(box,CB_ADDSTRING,0,(LPARAM)line);
    }
    if(!book.count)SendMessageW(box,CB_ADDSTRING,0,(LPARAM)L"No chapter markers");
    else if(book.chapter[0])SendMessageW(box,CB_ADDSTRING,0,(LPARAM)L"Introduction");
    book_enable(h,6108,book.count>0);
    book_enable(h,6121,book.count>0);
    book_range_set(GetDlgItem(h,6107),book.duration);
    for(int i=6105;i<=6107;i++)book_enable(h,i,TRUE);
    mark_count=book_load_marks(book.identity,marks,book.duration);
    book_marks(h,0);book_ready=TRUE;
    story_open_book(h);
}
static void book_progress(HWND h,unsigned at,unsigned total){
    WCHAR here[24],end[24],left[24],text[160];
    HWND whole=GetDlgItem(h,6107),part=GetDlgItem(h,6121);
    HWND capture=GetCapture();
    if(capture==whole)at=(unsigned)SendMessageW(whole,TBM_GETPOS,0,0);
    else if(capture==part)at=book_range.start+(unsigned)SendMessageW(part,TBM_GETPOS,0,0);
    else SendMessageW(whole,TBM_SETPOS,TRUE,at);
    book_time(here,at/1000);book_time(end,(total+999)/1000);
    book_time(left,book_left(total-at,book_rate));
    swprintf(text,160,L"%ls  /  %ls    ·    %ls left    ·    %u%%",here,end,left,(unsigned)((uint64_t)at*100/total));
    book_label(h,6109,text);
    if(capture!=part){
        BookSpan span=book_span(book.chapter,book.count,total,at);
        if(span.start!=book_range.start || span.end!=book_range.end)
            book_range_set(part,span.end-span.start);
        book_range=span;
        SendMessageW(part,TBM_SETPOS,TRUE,book.count?at-span.start:0);
    }
    unsigned row=book_range.row;
    if(!SendDlgItemMessageW(h,6108,CB_GETDROPPEDSTATE,0,0) &&
        (unsigned)SendDlgItemMessageW(h,6108,CB_GETCURSEL,0,0)!=row)
        SendDlgItemMessageW(h,6108,CB_SETCURSEL,row,0);
    book_enable(h,6123,book.count && row<book.count && (row>0 || book.chapter[0]));
    book_enable(h,6124,book.count && (row==book.count || row+1<book.count));
    if(book.count){
        book_time(here,(at-book_range.start)/1000);
        book_time(left,book_left(book_range.end-at,book_rate));
        swprintf(text,160,L"%ls   ·   %ls left",here,left);
        book_label(h,6122,text);
    }else book_label(h,6122,L"Use book progress");
}
static void book_update(HWND h){
    if(!book_thread)return;
    AcquireSRWLockExclusive(&book.lock);
    unsigned total=book.duration,at=book.position,waiting=book.waitingSegment;
    int state=book.state,paused=book.paused,sync=book.shelf;
    BOOL hold=book.hold,refresh=book.refreshMarks;
    book.refreshMarks=FALSE;
    ReleaseSRWLockExclusive(&book.lock);
    shelf_status(h,sync,hold);
    if(refresh && book_ready){
        mark_count=book_load_marks(book.identity,marks,book.duration);
        book_marks(h,0);
    }
    if(total){
        if(!book_ready)book_populate(h);
        book_progress(h,at,total);
        story_update(h,at);
        if(!hold && sync!=SHELF_CONFLICT && sync!=SHELF_DONE)world_follow(at);
        if(!hold)book_checkpoint(at,state,FALSE);
        if(sync && sync!=SHELF_BUSY){
            BOOL enabled=!hold && sync!=SHELF_CONFLICT && sync!=SHELF_DONE;
            for(int i=6105;i<=6107;i++)book_enable(h,i,enabled);
            book_enable(h,6108,enabled && book.count);book_enable(h,6121,enabled && book.count);
            if(!enabled){book_enable(h,6123,FALSE);book_enable(h,6124,FALSE);}
            book_enable(h,6131,enabled && mark_count>0);
        }
    }
    if(WaitForSingleObject(book_thread,0)==WAIT_OBJECT_0){book_stop();return;}
    book_label(h,6103,sync==SHELF_DONE?L"Restart":paused?L"Resume":L"Pause");
    WCHAR buffering[128];
    if(waiting)swprintf(buffering,128,L"Waiting for Audiobookshelf audio  ·  segment %u  ·  retrying…",waiting-1);
    book_label(h,6120,hold?L"Checking the latest listening position…":book_save_failed?L"Progress could not be saved on this device.":
        book_recall_failed?L"Could not remember the book for next time.":
        paused?L"Paused  ·  Music and Soundscapes are independent.":
        waiting && state!=BOOK_PLAYING?buffering:
        state==BOOK_LOADING?(book.stream[0]?L"Opening Audiobookshelf stream…":L"Preparing a temporary local copy…"):
        state==BOOK_PLAYING?(book.stream[0]?L"Streaming  ·  Audiobookshelf  ·  WASAPI Shared":L"Playing locally  ·  WASAPI Shared"):
        book.stream[0]?L"Buffering Audiobookshelf…":L"Preparing audio…");
}
static void book_seek(HWND h,int ms,BOOL relative){
    if(!book_thread)return;
    AcquireSRWLockExclusive(&book.lock);
    book.speed=book_rate;
    if(!book.hold && book.shelf!=SHELF_CONFLICT && book.shelf!=SHELF_DONE && book.duration && book.state<BOOK_FINISHED && WaitForSingleObject(book.stop,0)==WAIT_TIMEOUT){
        // Leave enough audio for an AAC frame when dragging all the way right.
        unsigned target=book_target(ms+(relative?(int)book.position:0),book.duration);
        book.target=book.position=min(target,book.duration>100?book.duration-100:0);
        book.revision++;
        if(!relative || ms)book.navigation++;
        free(book.next.pcm);book.next=(SceneClip){0};
        book.state=BOOK_WAITING;
        SetEvent(book.wake);SetEvent(book.shelfEvent);
    }
    ReleaseSRWLockExclusive(&book.lock);
    book_due=0;
    book_update(h);
}
static void book_start(HWND h){
    if(!job.shared && thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT){
        book_label(h,6120,L"Music is Exclusive. Stop music or select WASAPI Shared.");return;
    }
    const WCHAR *device=selected_endpoint();
    if(!device || wcslen(device)>=ARRAYSIZE(book.device)){
        book_label(h,6120,L"Choose an output device in the Audio menu.");return;
    }
    VoiceTone tone=book.tone;int volume=book.volume;
    memset(&book,0,sizeof(book));
    book.tone=tone;book.volume=volume;book.revision=1;
    book.speed=book_rate;book.rewind_seconds=book_rewind;book_range=(BookSpan){0};
    book_remembered=book_recall_failed=FALSE;
    book_saved=UINT32_MAX;book_due=GetTickCount64()+5000;book_save_failed=FALSE;
    SendDlgItemMessageW(h,6130,CB_RESETCONTENT,0,0);SetDlgItemTextW(h,6128,L"");
    SendDlgItemMessageW(h,6121,TBM_SETPOS,TRUE,0);book_label(h,6122,L"Chapter progress");
    wcscpy(book.device,device);
    GetDlgItemTextW(h,6101,book.path,MAX_PATH);
    wcscpy(book.stream,book_stream);
    if(!book.stream[0] && !shield_plain_local(book.path)){
        book_label(h,6120,L"Choose a local M4B or M4A. Network paths and links are blocked.");return;
    }
    SendDlgItemMessageW(h,6108,CB_RESETCONTENT,0,0);
    SendDlgItemMessageW(h,6107,TBM_SETPOS,TRUE,0);
    book_label(h,6109,L"--:--:--  /  --:--:--");
    book.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    book.wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    book.shelfEvent=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(book.stop && book.wake && book.shelfEvent && SetTimer(h,1,150,NULL))
        book_thread=CreateThread(NULL,0,book_decode,&book,0,NULL);
    if(!book_thread){
        if(book.stop)CloseHandle(book.stop);
        if(book.wake)CloseHandle(book.wake);
        if(book.shelfEvent)CloseHandle(book.shelfEvent);
        KillTimer(h,1);book_label(h,6120,L"Cannot start the audiobook worker.");return;
    }
    book_busy(h,TRUE);book_update(h);
}
static void book_sliders(HWND h,VoiceTone tone,int volume){
    AcquireSRWLockExclusive(&book.lock);
    book.tone=tone;book.volume=volume;
    ReleaseSRWLockExclusive(&book.lock);
    int values[]={volume,tone.warmth,tone.clarity,tone.treble};
    for(int i=0;i<4;i++){
        WCHAR number[24];
        swprintf(number,24,i?L"%+d dB":L"%d%%",values[i]);
        SendDlgItemMessageW(h,6110+i,TBM_SETPOS,TRUE,values[i]);
        book_label(h,6115+i,number);
    }
}
static void book_options(HWND h){
    static const WCHAR *const speeds[]={L"0.75×",L"1.0×",L"1.25×",L"1.5×",L"1.75×",L"2.0×"};
    static const WCHAR *const steps[]={L"Off",L"10 s",L"15 s",L"30 s",L"60 s"};
    chant_choices(h,6125,speeds,ARRAYSIZE(speeds));
    chant_choices(h,6126,steps+1,4);
    chant_choices(h,6127,steps,5);
    SendDlgItemMessageW(h,6125,CB_SETCURSEL,book_choice(L"Speed",6,1),0);
    SendDlgItemMessageW(h,6126,CB_SETCURSEL,book_choice(L"Skip",4,1),0);
    SendDlgItemMessageW(h,6127,CB_SETCURSEL,book_choice(L"Rewind",5,0),0);
}
static void book_settings(HWND h,int changed){
    unsigned rate=(unsigned)SendDlgItemMessageW(h,6125,CB_GETCURSEL,0,0);
    unsigned skip=(unsigned)SendDlgItemMessageW(h,6126,CB_GETCURSEL,0,0);
    unsigned rewind=(unsigned)SendDlgItemMessageW(h,6127,CB_GETCURSEL,0,0);
    if(rate>=ARRAYSIZE(book_rates) || skip>=4 || rewind>=5)return;
    book_skip=book_steps[skip+1];book_rewind=book_steps[rewind];
    WCHAR label[16];
    swprintf(label,16,L"-%u s",book_skip);book_label(h,6105,label);
    swprintf(label,16,L"+%u s",book_skip);book_label(h,6106,label);
    if(changed==6125)book_save_choice(L"Speed",rate);
    if(changed==6126)book_save_choice(L"Skip",skip);
    if(changed==6127){book_save_choice(L"Rewind",rewind);book_resume_hint(h);}
    if(book_rate!=book_rates[rate]){
        book_rate=book_rates[rate];
        if(book_thread)book_seek(h,0,TRUE);
    }
}
static BOOL book_draw(HWND h,NMCUSTOMDRAW *draw){
    if(draw->dwDrawStage!=CDDS_ITEMPREPAINT || draw->dwItemSpec!=TBCD_CHANNEL || !book_ready)
        return eq_draw_slider(h,draw);
    RECT r=draw->rc,fill=r;
    HWND slider=draw->hdr.hwndFrom;
    unsigned range=(unsigned)SendMessageW(slider,TBM_GETRANGEMAX,0,0);
    unsigned at=(unsigned)SendMessageW(slider,TBM_GETPOS,0,0);
    int width=r.right-r.left;
    if(!range || width<=0)return eq_draw_slider(h,draw);
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(draw->hdc,SKIN_PANEL);FillRect(draw->hdc,&r,brush);
    fill.right=r.left+MulDiv(width,at,range);
    SetDCBrushColor(draw->hdc,skin_color(skin.button,90,160,theme_ink()));FillRect(draw->hdc,&fill,brush);
    if(draw->hdr.idFrom==6107){
        SetDCBrushColor(draw->hdc,theme_ink());
        for(unsigned i=0;i<book.count;i++){
            int x=r.left+MulDiv(width,book.chapter[i],range);
            RECT tick={x,r.top-3,x+1,r.bottom+3};
            FillRect(draw->hdc,&tick,brush);
        }
    }
    SetWindowLongPtrW(h,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);return TRUE;
}
static INT_PTR CALLBACK book_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        static const WCHAR *const names[]={L"Original",L"Clear speech",L"Warm",L"Soft highs",L"Custom"};
        book_stream[0]=0;book_window=h;theme_dialog(h);
        SendDlgItemMessageW(h,6101,EM_SETLIMITTEXT,MAX_PATH-1,0);
        chant_choices(h,6114,names,ARRAYSIZE(names));
        SendDlgItemMessageW(h,6114,CB_SETCURSEL,0,0);
        for(int i=0;i<4;i++)SendDlgItemMessageW(h,6110+i,TBM_SETRANGE,FALSE,i?MAKELONG(-6,6):MAKELONG(0,100));
        SendDlgItemMessageW(h,6128,EM_SETLIMITTEXT,BOOK_NAME-1,0);
        SendDlgItemMessageW(h,6128,EM_SETCUEBANNER,TRUE,(LPARAM)L"Bookmark name (optional)");
        book_options(h);book_settings(h,0);
        book_sliders(h,voice_presets[0],60);book_busy(h,FALSE);
        if(book_recall(&book_previous)){
            SetDlgItemTextW(h,6101,book_previous.path);
            book_resume_hint(h);
        }else SecureZeroMemory(&book_previous,sizeof(book_previous));
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_QUERYENDSESSION){
        if(book_thread){book_due=0;book_update(h);}
        SetWindowLongPtrW(h,DWLP_MSGRESULT,TRUE);return TRUE;
    }
    if(msg==WM_DESTROY){book_stop();SecureZeroMemory(&book_previous,sizeof(book_previous));book_window=NULL;return TRUE;}
    if(msg==WM_TIMER){book_update(h);return TRUE;}
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && (note->idFrom==6107 || note->idFrom==6121))
            return book_draw(h,(NMCUSTOMDRAW*)lp);
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=6110 && note->idFrom<=6113)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_HSCROLL && lp){
        int id=GetDlgCtrlID((HWND)lp);
        if(id==6107 || id==6121){
            if(LOWORD(wp)!=TB_THUMBTRACK && LOWORD(wp)!=TB_ENDTRACK && book_ready){
                unsigned pos=(unsigned)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
                if(id==6121)pos=book_range.start+min(pos,book_range.end-book_range.start-1);
                book_seek(h,(int)pos,FALSE);
            }
        }else if(id>=6110 && id<=6113){
            int v[4];
            for(int i=0;i<4;i++)v[i]=(int)SendDlgItemMessageW(h,6110+i,TBM_GETPOS,0,0);
            book_sliders(h,(VoiceTone){v[1],v[2],v[3]},v[0]);
            if(id!=6110)SendDlgItemMessageW(h,6114,CB_SETCURSEL,4,0);
        }
        return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    switch(LOWORD(wp)){
    case 6101:
        if(HIWORD(wp)==EN_CHANGE){book_stream[0]=0;book_resume_hint(h);}
        return TRUE;
    case 6102:{
        if(book_thread)return TRUE;
        WCHAR path[MAX_PATH]={0};
        OPENFILENAMEW picker={0};picker.lStructSize=sizeof(picker);picker.hwndOwner=h;
        picker.lpstrFilter=L"Audiobooks\0*.m4b;*.m4a\0";
        picker.lpstrTitle=L"Choose a local audiobook";
        picker.lpstrFile=path;picker.nMaxFile=MAX_PATH;
        picker.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_DONTADDTORECENT;
        if(shield_file_picker_mode(&picker,FALSE,FALSE,TRUE))SetDlgItemTextW(h,6101,path);
        return TRUE;
    }
    case 6136:if(book_ready)story_open(h);return TRUE;
    case 6133:{
        if(book_thread)return TRUE;
        WCHAR path[MAX_PATH];
        GetDlgItemTextW(h,6101,path,MAX_PATH);
        WCHAR stream[80]={0};
        if(book_stream[0])path[0]=0;
        if(shelf_browser(h,path,stream)){
            SetDlgItemTextW(h,6101,path);
            wcscpy(book_stream,stream);
            book_start(h);
        }
        return TRUE;
    }
    case 6135:{
        if(!book_thread)return TRUE;
        AcquireSRWLockShared(&book.lock);
        int conflict=book.shelf==SHELF_CONFLICT;
        unsigned server=book.remoteMs,local=book.localMs;
        ReleaseSRWLockShared(&book.lock);
        if(conflict){
            WCHAR pc[24],phone[24],question[370];
            book_time(pc,local/1000);book_time(phone,server/1000);
            swprintf(question,370,L"Storyteller: %ls    Audiobookshelf: %ls\n\nYes — keep this PC and update the server.\nNo — use the server and discard unsent local progress.\nCancel — stay paused.\n\nThis also chooses between conflicting bookmarks.",pc,phone);
            int answer=MessageBoxW(h,question,L"Audiobookshelf conflict",MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONWARNING);
            if(answer==IDCANCEL || !book_thread)return TRUE;
            AcquireSRWLockExclusive(&book.lock);
            if(book.shelf==SHELF_CONFLICT && book.remoteMs==server && book.localMs==local){
                book.decision=answer==IDYES?SYNC_PC:SYNC_PHONE;book.hold=TRUE;
            }
            ReleaseSRWLockExclusive(&book.lock);
        }else{
            AcquireSRWLockExclusive(&book.lock);
            if(!book.decision)book.decision=SYNC_RETRY;
            ReleaseSRWLockExclusive(&book.lock);
        }
        SetEvent(book.shelfEvent);
        return TRUE;
    }
    case 6103:
        if(!book_thread)book_start(h);
        else{
            AcquireSRWLockExclusive(&book.lock);
            if(!book.hold && book.shelf!=SHELF_CONFLICT){
                if(book.paused && book.shelf!=SHELF_NONE && book.shelf!=SHELF_BUSY){
                    book.hold=TRUE;
                    book.decision=book.shelf==SHELF_DONE?SYNC_RESTART:SYNC_RESUME;
                }
                book.paused=!book.paused;
                SetEvent(book.shelfEvent);
            }
            ReleaseSRWLockExclusive(&book.lock);
            book_due=0;book_update(h);
        }
        return TRUE;
    case 6104:book_stop();return TRUE;
    case 6105:case 6106:book_seek(h,(LOWORD(wp)==6105?-1000:1000)*(int)book_skip,TRUE);return TRUE;
    case 6123:case 6124:
        if(book_ready && book.count){
            unsigned row=book_range.row;
            if(LOWORD(wp)==6123)book_seek(h,row?book.chapter[row-1]:0,FALSE);
            else if(row==book.count)book_seek(h,book.chapter[0],FALSE);
            else if(row+1<book.count)book_seek(h,book.chapter[row+1],FALSE);
        }
        return TRUE;
    case 6125:case 6126:case 6127:
        if(HIWORD(wp)==CBN_SELCHANGE)book_settings(h,LOWORD(wp));
        return TRUE;
    case 6129:case 6132:book_edit_mark(h,LOWORD(wp)==6129);return TRUE;
    case 6131:{
        int row=(int)SendDlgItemMessageW(h,6130,CB_GETCURSEL,0,0);
        if(book_ready && row>=0 && row<mark_count)book_seek(h,marks[row].ms,FALSE);
        return TRUE;
    }
    case 6108:case 6114:
        if(HIWORD(wp)==CBN_SELCHANGE){
            int row=(int)SendDlgItemMessageW(h,LOWORD(wp),CB_GETCURSEL,0,0);
            if(LOWORD(wp)==6114){
                if((unsigned)row<ARRAYSIZE(voice_presets))book_sliders(h,voice_presets[row],book.volume);
            }else if(book_ready && row>=0 && (unsigned)row<=book.count)
                book_seek(h,(unsigned)row==book.count?0:book.chapter[row],FALSE);
        }
        return TRUE;
    }
    return FALSE;
}
static void open_book(HWND owner){
    if(book_window){ShowWindow(book_window,SW_RESTORE);SetForegroundWindow(book_window);return;}
    HWND h=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6100),owner,book_dialog,0);
    if(h)ShowWindow(h,SW_SHOW);
    else MessageBoxW(owner,L"Could not open Audiobooks.",L"MANTRA",MB_OK);
}
