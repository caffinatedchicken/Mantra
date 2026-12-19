// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book.h"
static HWND book_window;
static HANDLE book_thread;
static BookPlayer book;
static void book_label(HWND h,int id,const WCHAR *s){
    WCHAR old[200];
    GetDlgItemTextW(h,id,old,200);
    if(wcscmp(old,s))SetDlgItemTextW(h,id,s);
}
static void book_time(WCHAR *s,unsigned t){
    swprintf(s,24,L"%02u:%02u:%02u",t/3600,t/60%60,t%60);
}
static void book_busy(HWND h,BOOL busy){
    EnableWindow(GetDlgItem(h,6101),!busy);
    EnableWindow(GetDlgItem(h,6102),!busy);
    EnableWindow(GetDlgItem(h,6104),busy);
    if(!busy){
        SetDlgItemTextW(h,6103,L"Play");
        for(int i=6105;i<=6108;i++)EnableWindow(GetDlgItem(h,i),FALSE);
    }
}
static void book_stop(void){
    if(!book_thread)return;
    SetEvent(book.stop);
    WaitForSingleObject(book_thread,INFINITE);
    CloseHandle(book_thread);book_thread=NULL;
    CloseHandle(book.stop);CloseHandle(book.wake);
    KillTimer(book_window,1);
    book_busy(book_window,FALSE);
    SetDlgItemTextW(book_window,6120,book.failure?book.failure:
        book.state==BOOK_FINISHED?L"Finished  ·  Play again from the beginning.":L"Stopped");
}
static void book_update(HWND h){
    if(!book_thread)return;
    AcquireSRWLockShared(&book.lock);
    unsigned total=book.duration,at=book.position,count=book.count;
    int state=book.state,paused=book.paused;
    ReleaseSRWLockShared(&book.lock);
    if(total){
        WCHAR here[24],end[24],text[80];
        book_time(here,at);book_time(end,total);
        swprintf(text,80,L"%ls  /  %ls",here,end);
        book_label(h,6109,text);
        HWND bar=GetDlgItem(h,6107);
        if(!IsWindowEnabled(bar)){
            SendMessageW(bar,TBM_SETRANGEMAX,TRUE,total-1);
            for(int id=6105;id<=6107;id++)EnableWindow(GetDlgItem(h,id),TRUE);
            HWND box=GetDlgItem(h,6108);
            for(unsigned i=0;i<count;i++){
                book_time(here,book.chapter[i]);
                swprintf(text,80,L"Chapter %u   ·   %ls",i+1,here);
                SendMessageW(box,CB_ADDSTRING,0,(LPARAM)text);
            }
            if(!count)SendMessageW(box,CB_ADDSTRING,0,(LPARAM)L"No chapter markers");
            EnableWindow(box,count>0);
        }
        if(GetCapture()!=bar)SendMessageW(bar,TBM_SETPOS,TRUE,at);
        unsigned row=0;
        while(row+1<count && book.chapter[row+1]<=at)row++;
        if(!SendDlgItemMessageW(h,6108,CB_GETDROPPEDSTATE,0,0))
            SendDlgItemMessageW(h,6108,CB_SETCURSEL,row,0);
    }
    if(WaitForSingleObject(book_thread,0)==WAIT_OBJECT_0){book_stop();return;}
    book_label(h,6103,paused?L"Resume":L"Pause");
    book_label(h,6120,paused?L"Paused  ·  Music and Soundscapes are independent.":
        state==BOOK_LOADING?L"Preparing a temporary local copy…":
        state==BOOK_PLAYING?L"Playing locally  ·  WASAPI Shared":L"Preparing audio…");
}
static void book_seek(HWND h,int seconds,BOOL relative){
    if(!book_thread)return;
    AcquireSRWLockExclusive(&book.lock);
    if(book.duration && book.state<BOOK_FINISHED && WaitForSingleObject(book.stop,0)==WAIT_TIMEOUT){
        book.target=book.position=book_target(seconds+(relative?(int)book.position:0),book.duration);
        book.revision++;
        free(book.next.pcm);book.next=(SceneClip){0};
        book.state=BOOK_WAITING;
        SetEvent(book.wake);
    }
    ReleaseSRWLockExclusive(&book.lock);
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
    wcscpy(book.device,device);
    GetDlgItemTextW(h,6101,book.path,MAX_PATH);
    if(!shield_plain_local(book.path)){
        book_label(h,6120,L"Choose a local M4B or M4A. Network paths and links are blocked.");return;
    }
    SendDlgItemMessageW(h,6108,CB_RESETCONTENT,0,0);
    SendDlgItemMessageW(h,6107,TBM_SETPOS,TRUE,0);
    book_label(h,6109,L"--:--:--  /  --:--:--");
    book.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    book.wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(book.stop && book.wake && SetTimer(h,1,150,NULL))
        book_thread=CreateThread(NULL,0,book_decode,&book,0,NULL);
    if(!book_thread){
        if(book.stop)CloseHandle(book.stop);
        if(book.wake)CloseHandle(book.wake);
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
static INT_PTR CALLBACK book_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        static const WCHAR *const names[]={L"Original",L"Clear speech",L"Warm",L"Soft highs",L"Custom"};
        book_window=h;theme_dialog(h);
        SendDlgItemMessageW(h,6101,EM_SETLIMITTEXT,MAX_PATH-1,0);
        chant_choices(h,6114,names,ARRAYSIZE(names));
        SendDlgItemMessageW(h,6114,CB_SETCURSEL,0,0);
        for(int i=0;i<4;i++)SendDlgItemMessageW(h,6110+i,TBM_SETRANGE,FALSE,i?MAKELONG(-6,6):MAKELONG(0,100));
        book_sliders(h,voice_presets[0],60);book_busy(h,FALSE);
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_DESTROY){book_stop();book_window=NULL;return TRUE;}
    if(msg==WM_TIMER){book_update(h);return TRUE;}
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && (note->idFrom==6107 || (note->idFrom>=6110 && note->idFrom<=6113)))
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_HSCROLL && lp){
        int id=GetDlgCtrlID((HWND)lp);
        if(id==6107){
            if(LOWORD(wp)!=TB_THUMBTRACK && LOWORD(wp)!=TB_ENDTRACK)
                book_seek(h,(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0),FALSE);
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
    case 6103:
        if(!book_thread)book_start(h);
        else{
            AcquireSRWLockExclusive(&book.lock);book.paused=!book.paused;ReleaseSRWLockExclusive(&book.lock);
            book_update(h);
        }
        return TRUE;
    case 6104:book_stop();return TRUE;
    case 6105:case 6106:book_seek(h,LOWORD(wp)==6105?-15:15,TRUE);return TRUE;
    case 6108:case 6114:
        if(HIWORD(wp)==CBN_SELCHANGE){
            int row=(int)SendDlgItemMessageW(h,LOWORD(wp),CB_GETCURSEL,0,0);
            if(LOWORD(wp)==6114){
                if((unsigned)row<ARRAYSIZE(voice_presets))book_sliders(h,voice_presets[row],book.volume);
            }else if(book_thread && (unsigned)row<book.count)book_seek(h,book.chapter[row],FALSE);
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
