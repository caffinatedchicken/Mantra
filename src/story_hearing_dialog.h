// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story_hearing_api.h"
#define HEAR_ROOT L"Software\\MANTRA\\Audiobooks"
static int hearing_seen;
static void st_hear_remember(const WCHAR*name,const WCHAR*path){
    DATA_BLOB plain={(DWORD)((wcslen(path)+1)*sizeof(WCHAR)),(BYTE*)path},sealed={0};
    if(CryptProtectData(&plain,NULL,NULL,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&sealed)){
        RegSetKeyValueW(HKEY_CURRENT_USER,HEAR_ROOT,name,REG_BINARY,sealed.pbData,sealed.cbData);LocalFree(sealed.pbData);
    }
}
static void st_hear_recall(const WCHAR*name,WCHAR*path){
    BYTE data[4096];DWORD n=sizeof(data);
    if(RegGetValueW(HKEY_CURRENT_USER,HEAR_ROOT,name,RRF_RT_REG_BINARY,NULL,data,&n)!=ERROR_SUCCESS)return;
    DATA_BLOB sealed={n,data},plain={0};
    if(CryptUnprotectData(&sealed,NULL,NULL,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&plain)){
        if(plain.cbData>=sizeof(WCHAR)&&plain.cbData<=MAX_PATH*sizeof(WCHAR)&&!(plain.cbData%sizeof(WCHAR))&&((WCHAR*)plain.pbData)[plain.cbData/sizeof(WCHAR)-1]==0)
            memcpy(path,plain.pbData,plain.cbData);
        SecureZeroMemory(plain.pbData,plain.cbData);LocalFree(plain.pbData);
    }
}
#undef HEAR_ROOT
static BOOL st_hear_pick(HWND h,WCHAR*path,const WCHAR*title,const WCHAR*filter){
    OPENFILENAMEW p={0};p.lStructSize=sizeof(p);p.hwndOwner=h;p.lpstrTitle=title;p.lpstrFilter=filter;p.lpstrFile=path;p.nMaxFile=MAX_PATH;
    p.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_DONTADDTORECENT;
    return shield_local_open(&p)&&shield_plain_local(path);
}
static void st_hear_files(HWND h,HearingConfig*c){
    SendDlgItemMessageW(h,6557,LB_RESETCONTENT,0,0);
    for(unsigned i=0;i<c->file_count;i++)SendDlgItemMessageW(h,6557,LB_ADDSTRING,0,(LPARAM)c->files[i]);
}
static INT_PTR CALLBACK st_hear_config(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    HearingConfig*c=(HearingConfig*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        c=(HearingConfig*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);theme_dialog(h);
        SetDlgItemTextW(h,6551,c->model);SetDlgItemTextW(h,6553,c->vad);
        const WCHAR *choices[]={L"Auto",L"English",L"Danish"};chant_choices(h,6555,choices,3);
        SendDlgItemMessageW(h,6555,CB_SETCURSEL,c->language,0);SetDlgItemInt(h,6556,c->threads,FALSE);
        st_hear_files(h,c);book_enable(h,6558,!c->local_book);book_enable(h,6559,!c->local_book);
        return TRUE;
    }
    if(msg==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}
    if(msg!=WM_COMMAND||!c)return FALSE;
    switch(LOWORD(wp)){
    case 6552:
    case 6554:{
        int vad=LOWORD(wp)==6554;WCHAR path[MAX_PATH]=L"";
        if(st_hear_pick(h,path,vad?L"Choose local VAD model":L"Choose local speech model",L"Model files\0*.bin;*.ggml\0All files\0*.*\0")){
            wcscpy(vad?c->vad:c->model,path);SetDlgItemTextW(h,vad?6553:6551,path);
        }return TRUE;
    }
    case 6558:{
        if(c->file_count<HEAR_MAX_FILES&&st_hear_pick(h,c->files[c->file_count],L"Add next local audio file in book order",L"Local audiobooks\0*.m4b;*.m4a\0")){
            c->file_count++;st_hear_files(h,c);
        }return TRUE;
    }
    case 6559:{
        int i=(int)SendDlgItemMessageW(h,6557,LB_GETCURSEL,0,0);
        if(i>=0&&(unsigned)i<c->file_count){
            memmove(c->files+i,c->files+i+1,(c->file_count-i-1)*sizeof(c->files[0]));c->file_count--;st_hear_files(h,c);
        }return TRUE;
    }
    case IDOK:{
        BOOL valid=FALSE;unsigned threads=GetDlgItemInt(h,6556,&valid,FALSE);
        if(!valid||threads<1||threads>128||!c->model[0]||!c->vad[0]||!c->file_count){SetDlgItemTextW(h,6560,L"Choose both models, local audio, and 1–128 CPU threads.");return TRUE;}
        c->threads=threads;c->language=(unsigned)SendDlgItemMessageW(h,6555,CB_GETCURSEL,0,0);
        EndDialog(h,IDOK);return TRUE;
    }
    case IDCANCEL:EndDialog(h,IDCANCEL);return TRUE;
    }return FALSE;
}
static void st_hear_start(HWND h){
    HearingStatus info;hearing_status(&info);if(info.running||sensor_job||!book_ready)return;
    HearingConfig*c=calloc(1,sizeof(*c));if(!c)return;
    wcscpy(c->identity,book.identity);c->duration=book.duration;
    c->local_book=!book.stream[0];
    if(c->local_book){c->file_count=1;wcscpy(c->files[0],book.path);}
    SYSTEM_INFO sys;GetSystemInfo(&sys);unsigned threads=sys.dwNumberOfProcessors>1?sys.dwNumberOfProcessors-1:1;
    c->threads=book_choice(L"HearingThreads",129,min(128,threads));c->language=book_choice(L"HearingLanguage",3,0);
    st_hear_recall(L"HearingModel",c->model);st_hear_recall(L"HearingVAD",c->vad);
    if(DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6550),h,st_hear_config,(LPARAM)c)==IDOK&&
        IsWindow(h)&&book_ready&&c->duration==book.duration&&!wcscmp(c->identity,book.identity)){
        c->existing_count=score_edit.count;for(unsigned i=0;i<c->existing_count;i++)c->existing[i]=score_edit.cues[i].ms;
        if(hearing_start(c)){
            hearing_seen=0;st_sensor_free(sensor_result);sensor_result=NULL;st_sensor_list(h);
            st_hear_remember(L"HearingModel",c->model);st_hear_remember(L"HearingVAD",c->vad);
            book_save_choice(L"HearingLanguage",c->language);book_save_choice(L"HearingThreads",c->threads);
        }else st_sensor_status(h,L"Could not start local transcription.");
    }
    SecureZeroMemory(c,sizeof(*c));free(c);
}
static void st_hear_poll(void){
    HWND h=story_window;if(!h)return;
    HearingStatus info;hearing_status(&info);
    book_enable(h,6545,!info.running&&!sensor_job);book_enable(h,6536,!info.running&&!sensor_job);
    book_enable(h,6546,info.running);book_enable(h,6547,info.running);
    book_enable(h,6548,!info.running&&!sensor_job);book_enable(h,6562,info.model_hash[0]!=0);
    SetDlgItemTextW(h,6546,info.paused?L"Resume":L"Pause");
    WCHAR line[350];
    if(info.running&&info.total){
        WCHAR elapsed[24],eta[24];book_time(elapsed,info.elapsed);book_time(eta,info.eta);
        swprintf(line,350,L"%ls · chunk %u/%u · elapsed %ls · ETA %ls",info.paused?L"Paused (unfinished chunk will restart)":info.status,
                 min(info.done+1,info.total),info.total,elapsed,info.eta?eta:L"measuring");
    }else wcscpy(line,info.paused?L"Paused":info.status);
    SetDlgItemTextW(h,6549,line);
    if(info.success&&!hearing_seen&&!sensor_job&&book_ready){
        size_t cap=book.duration/story_suggest_defaults().min_scene_ms+1;
        StorySensorJob *job=calloc(1,sizeof(*job));if(!job)return;
        job->proposals=calloc(cap,sizeof(*job->proposals));job->hidden=calloc(cap,1);
        if(!job->proposals||!job->hidden){st_sensor_free(job);return;}
        int n=hearing_result(book.identity,book.duration,job->proposals,cap);
        if(n<0){st_sensor_free(job);return;}
        wcscpy(job->identity,book.identity);job->duration=book.duration;job->count=(size_t)n;
        if(!story_read_discards(job->identity,job->duration,job->proposals,job->hidden,job->count)){st_sensor_free(job);st_sensor_status(h,L"Could not read local discards.");return;}
        hearing_seen=1;st_sensor_free(sensor_result);sensor_result=job;st_sensor_list(h);
        swprintf(line,350,L"%u speech segments · %u filtered · %d proposals · nothing auto-applied",info.segments,info.dropped,(int)SendDlgItemMessageW(h,6537,LB_GETCOUNT,0,0));
        st_sensor_status(h,line);
    }
}
static void st_hear_action(HWND h,int id){
    HearingStatus s;hearing_status(&s);
    switch(id){
    case 6545:st_hear_start(h);break;
    case 6546:hearing_pause(!s.paused);break;
    case 6547:hearing_cancel();break;
    case 6548:
        if(!s.running&&MessageBoxW(h,L"Delete all locally saved transcript chunks for this edition? Accepted cues and discards remain.",L"Delete transcript",MB_YESNO|MB_ICONQUESTION)==IDYES){
            if(hearing_delete(book.identity,book.duration)){st_sensor_free(sensor_result);sensor_result=NULL;st_sensor_list(h);st_sensor_status(h,L"Local transcript deleted.");}
            else st_sensor_status(h,L"Could not delete the local transcript.");
        }break;
    case 6562:{
        WCHAR text[350];swprintf(text,350,L"Speech model: %llu bytes\nSHA-256: %ls\n\nVAD model: %llu bytes\nSHA-256: %ls",
            (unsigned long long)s.model_bytes,s.model_hash,(unsigned long long)s.vad_bytes,s.vad_hash);
        MessageBoxW(h,text,L"Local model identity",MB_OK|MB_ICONINFORMATION);break;
    }
    }st_hear_poll();
}
