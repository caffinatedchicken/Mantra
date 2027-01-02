// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story_transcript.h"
#include "story_proposal.h"
#include "story_hearing_api.h"

// One disposable job per import. The worker has no HWND or mutable book state.
// Only lexicon evidence and counts survive parsing; paths and text are freed.
typedef struct {
    WCHAR path[MAX_PATH],identity[80];
    unsigned duration,existing[ST_CUES];
    size_t existing_count;
    HANDLE cancel,thread;
    StoryTranscriptFormat format;
    StoryTranscript stats;
    StoryProposal *proposals;
    unsigned char *hidden;
    size_t count;
    int hearing_preview,brain_on;
    unsigned brain_pending;
} StorySensorJob;
static StorySensorJob *sensor_job,*sensor_result;
static int st_brain_show;
static void st_sensor_free(StorySensorJob *job){
    if(!job)return;
    if(job->thread)CloseHandle(job->thread);
    if(job->cancel)CloseHandle(job->cancel);
    story_transcript_free(&job->stats);
    free(job->proposals);free(job->hidden);free(job);
}
static int st_sensor_cancelled(void *p){
    return WaitForSingleObject(((StorySensorJob*)p)->cancel,0)==WAIT_OBJECT_0;
}
static DWORD WINAPI st_sensor_worker(void *p){
    StorySensorJob *job=p;
    HANDLE file=INVALID_HANDLE_VALUE;
    unsigned char *data=NULL;
    LARGE_INTEGER size;
    job->stats.error=ST_TR_IO;
    if(st_sensor_cancelled(job))goto done;
    if(!shield_plain_local(job->path))goto done;
    file=CreateFileW(job->path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                     FILE_FLAG_SEQUENTIAL_SCAN|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(file==INVALID_HANDLE_VALUE || GetFileType(file)!=FILE_TYPE_DISK || !GetFileSizeEx(file,&size))goto done;
    BY_HANDLE_FILE_INFORMATION info;
    if(!GetFileInformationByHandle(file,&info) || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))goto done;
    if(size.QuadPart>ST_TRANSCRIPT_BYTES){job->stats.error=ST_TR_LIMIT;goto done;}
    if(size.QuadPart<=0){job->stats.error=ST_TR_FORMAT;goto done;}
    data=malloc((size_t)size.QuadPart);
    if(!data){job->stats.error=ST_TR_MEMORY;goto done;}
    for(size_t n=0;n<(size_t)size.QuadPart;){
        if(st_sensor_cancelled(job))goto done;
        DWORD got=0,want=(DWORD)min((size_t)65536,(size_t)size.QuadPart-n);
        if(!ReadFile(file,data+n,want,&got,NULL) || !got)goto done;
        n+=got;
    }
    CloseHandle(file);file=INVALID_HANDLE_VALUE;
    job->stats=story_transcript_parse(data,(size_t)size.QuadPart,job->format,job->duration,st_sensor_cancelled,job);
    free(data);data=NULL;
    if(job->stats.error)goto done;
    size_t capacity=job->duration/story_suggest_defaults().min_scene_ms+1;
    job->proposals=calloc(capacity,sizeof(*job->proposals));
    job->hidden=calloc(capacity,1);
    if(!job->proposals || !job->hidden){job->stats.error=ST_TR_MEMORY;goto done;}
    int n=story_suggest_cancel(job->stats.segments,job->stats.count,job->duration,
        job->existing,job->existing_count,NULL,job->proposals,capacity,st_sensor_cancelled,job);
    if(n<0){job->stats.error=ST_TR_FORMAT;goto done;}
    job->count=(size_t)n;
done:
    if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    free(data);
    story_transcript_free(&job->stats);
    SecureZeroMemory(job->path,sizeof(job->path));
    if(st_sensor_cancelled(job))job->stats.error=ST_TR_CANCELLED;
    return 0;
}
static int st_sensor_current(const StorySensorJob *job){
    return job && book_ready && job->duration==book.duration && !wcscmp(job->identity,book.identity);
}
static void st_sensor_stop(int wait){
    if(sensor_job){
        SetEvent(sensor_job->cancel);
        if(wait){WaitForSingleObject(sensor_job->thread,INFINITE);st_sensor_free(sensor_job);sensor_job=NULL;}
    }
    st_sensor_free(sensor_result);sensor_result=NULL;
}
static void st_sensor_status(HWND h,const WCHAR *s){SetDlgItemTextW(h,6542,s);}
static void st_sensor_buttons(HWND h){
    int selected=(int)SendDlgItemMessageW(h,6537,LB_GETCURSEL,0,0)>=0;
    int rows=(int)SendDlgItemMessageW(h,6537,LB_GETCOUNT,0,0)>0;
    HearingStatus hearing;hearing_status(&hearing);book_enable(h,6536,!sensor_job&&!hearing.running);
    book_enable(h,6538,selected && !sensor_job);
    book_enable(h,6539,rows && !sensor_job);
    book_enable(h,6541,selected && !sensor_job);
    book_enable(h,6543,!sensor_job);
    book_enable(h,6544,sensor_job!=NULL);
}
static void st_sensor_list(HWND h){
    HWND box=GetDlgItem(h,6537);
    SendMessageW(box,WM_SETREDRAW,FALSE,0);
    SendMessageW(box,LB_RESETCONTENT,0,0);
    unsigned brain_hidden=0;
    if(st_sensor_current(sensor_result)){
        for(size_t i=0;i<sensor_result->count;i++){
            StoryProposal *p=sensor_result->proposals+i;
            if(sensor_result->hidden[i] || story_proposal_near(&score_edit,p->ms))continue;
            if(p->brain==ST_BRAIN_MENTIONED)++brain_hidden;
            if(!story_brain_visible(p,st_brain_show))continue;
            StoryTags t=story_proposal_tags(&score_edit,p);
            WCHAR time[24],words[3][ST_SUGGEST_WORD],line[300];
            st_time(time,p->ms);
            for(int j=0;j<3;j++){
                words[j][0]=0;
                MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,p->evidence[j],-1,words[j],ST_SUGGEST_WORD);
            }
            swprintf(line,300,L"%ls · %ls%ls · %d%% · %ls / %ls / %ls · %ls / %d%% / %ls",
                time,world_names[p->place],p->brain==ST_BRAIN_UNSURE?L" ?":p->brain==ST_BRAIN_MENTIONED?L" [hidden]":L"",p->confidence,words[0],words[1],words[2],moods[t.mood],t.energy,styles[t.style]);
            LRESULT row=SendMessageW(box,LB_ADDSTRING,0,(LPARAM)line);
            if(row>=0)SendMessageW(box,LB_SETITEMDATA,row,(LPARAM)i);
        }
    }
    WCHAR label[160];
    int brain_on=st_sensor_current(sensor_result)&&sensor_result->brain_on;
    if(brain_on)swprintf(label,160,L"Brain: %u hidden · show (%u pending)",brain_hidden,sensor_result->brain_pending);
    else wcscpy(label,L"Brain off");
    SetDlgItemTextW(h,6569,label);book_enable(h,6569,brain_on&&brain_hidden);
    CheckDlgButton(h,6569,st_brain_show?BST_CHECKED:BST_UNCHECKED);
    SendMessageW(box,LB_SETHORIZONTALEXTENT,1100,0);
    SendMessageW(box,LB_SETCURSEL,0,0);
    SendMessageW(box,WM_SETREDRAW,TRUE,0);InvalidateRect(box,NULL,TRUE);
    st_sensor_buttons(h);
}
static void st_sensor_poll(void){
    if(!sensor_job)return;
    if(!st_sensor_current(sensor_job) || !story_window)SetEvent(sensor_job->cancel);
    if(WaitForSingleObject(sensor_job->thread,0)!=WAIT_OBJECT_0)return;
    StorySensorJob *job=sensor_job;sensor_job=NULL;
    CloseHandle(job->thread);job->thread=NULL;
    HWND h=story_window;
    if(!h || !st_sensor_current(job)){st_sensor_free(job);return;}
    if(st_sensor_cancelled(job))job->stats.error=ST_TR_CANCELLED;
    if(job->stats.error){
        WCHAR msg[160];MultiByteToWideChar(CP_UTF8,0,story_transcript_message(job->stats.error),-1,msg,160);
        st_sensor_status(h,msg);st_sensor_free(job);st_sensor_buttons(h);return;
    }
    if(!story_read_discards(job->identity,job->duration,job->proposals,job->hidden,job->count)){
        st_sensor_status(h,L"Could not read local discards. No proposals shown.");st_sensor_free(job);st_sensor_buttons(h);return;
    }
    sensor_result=job;st_sensor_list(h);
    WCHAR status[240];
    swprintf(status,240,L"%u cues read · %u skipped (%u past end, %u duplicates) · %u shortened · %d proposals",
        (unsigned)job->stats.read,(unsigned)(job->stats.skipped_invalid+job->stats.dropped_past_end+job->stats.duplicates),
        (unsigned)job->stats.dropped_past_end,(unsigned)job->stats.duplicates,(unsigned)job->stats.truncated,
        (int)SendDlgItemMessageW(h,6537,LB_GETCOUNT,0,0));
    st_sensor_status(h,status);
}
static void st_sensor_start(HWND h){
    HearingStatus hearing;hearing_status(&hearing);if(sensor_job||hearing.running)return;
    StorySensorJob *job=calloc(1,sizeof(*job));
    if(!job){st_sensor_status(h,L"Not enough memory.");return;}
    wcscpy(job->identity,book.identity);job->duration=book.duration;
    OPENFILENAMEW picker={0};picker.lStructSize=sizeof(picker);picker.hwndOwner=h;
    picker.lpstrFilter=L"Transcripts (*.srt;*.vtt;*.tsv;*.txt)\0*.srt;*.vtt;*.tsv;*.txt\0";
    picker.lpstrTitle=L"Choose local whole-book transcript";
    picker.lpstrFile=job->path;picker.nMaxFile=MAX_PATH;
    picker.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_DONTADDTORECENT;
    // Always use the local-only browser, even when a music/share lease is active.
    if(!shield_local_open(&picker) || !IsWindow(h) || !st_sensor_current(job)){
        st_sensor_free(job);return;
    }
    if(!shield_plain_local(job->path)){st_sensor_status(h,L"Choose a local file; network paths and links are blocked.");st_sensor_free(job);return;}
    const WCHAR *ext=wcsrchr(job->path,L'.');
    if(ext && !_wcsicmp(ext,L".srt"))job->format=ST_TR_SRT;
    else if(ext && !_wcsicmp(ext,L".vtt"))job->format=ST_TR_VTT;
    else if(ext && (!_wcsicmp(ext,L".tsv") || !_wcsicmp(ext,L".txt")))job->format=ST_TR_TSV;
    else{st_sensor_status(h,L"Choose .srt, .vtt, .tsv or .txt.");st_sensor_free(job);return;}
    job->existing_count=score_edit.count;
    for(int i=0;i<score_edit.count;i++)job->existing[i]=score_edit.cues[i].ms;
    job->cancel=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(job->cancel)job->thread=CreateThread(NULL,0,st_sensor_worker,job,0,NULL);
    if(!job->thread){st_sensor_free(job);st_sensor_status(h,L"Could not start the transcript worker.");return;}
    SetThreadPriority(job->thread,THREAD_PRIORITY_BELOW_NORMAL);
    st_sensor_free(sensor_result);sensor_result=NULL;sensor_job=job;
    st_sensor_list(h);st_sensor_status(h,L"Reading locally and suggesting scenes…");
}
static int st_sensor_selected(HWND h){
    LRESULT row=SendDlgItemMessageW(h,6537,LB_GETCURSEL,0,0);
    if(row<0)return -1;
    LRESULT i=SendDlgItemMessageW(h,6537,LB_GETITEMDATA,row,0);
    return i>=0 && sensor_result && (size_t)i<sensor_result->count?(int)i:-1;
}
static void st_sensor_action(HWND h,int id){
    if(id==6569){st_brain_show=IsDlgButtonChecked(h,6569)==BST_CHECKED;st_sensor_list(h);return;}
    if(id==6536){st_sensor_start(h);return;}
    if(id==6544){if(sensor_job)SetEvent(sensor_job->cancel);st_sensor_status(h,L"Cancelling…");return;}
    if(id==6537){st_sensor_buttons(h);return;}
    if(sensor_job)return;
    if(id==6543){
        if(!story_clear_discards(book.identity,book.duration)){st_sensor_status(h,L"Could not clear local discards.");return;}
        if(st_sensor_current(sensor_result))memset(sensor_result->hidden,0,sensor_result->count);
        st_sensor_list(h);st_sensor_status(h,L"Discards cleared for this edition. Re-import to see all eligible scenes.");return;
    }
    if(!st_sensor_current(sensor_result))return;
    int i=st_sensor_selected(h);
    if(id==6541){
        if(i<0)return;
        StoryProposal *p=sensor_result->proposals+i;
        if(!story_write_discard(book.identity,book.duration,p->ms,p->place)){st_sensor_status(h,L"Could not save discard locally.");return;}
        for(size_t j=0;j<sensor_result->count;j++)
            if(story_discard_matches(p->ms,p->place,sensor_result->proposals+j))sensor_result->hidden[j]=1;
        st_sensor_list(h);st_sensor_status(h,L"Discard remembered for this edition.");return;
    }
    StoryTimeline next=score_edit;
    StoryAcceptResult r;
    if(id==6538){
        if(i<0 || sensor_result->hidden[i])return;
        r=story_accept_proposals(&next,book.duration,sensor_result->proposals+i,NULL,1,0);
    }else{
        BOOL valid=FALSE;unsigned threshold=GetDlgItemInt(h,6540,&valid,FALSE);
        if(!valid || threshold>100){st_sensor_status(h,L"Enter a confidence threshold between 0 and 100.");return;}
        unsigned char *skip=calloc(sensor_result->count? sensor_result->count:1,1);
        if(!skip){st_sensor_status(h,L"Not enough memory.");return;}
        for(size_t j=0;j<sensor_result->count;j++)skip[j]=sensor_result->hidden[j]||!story_brain_visible(sensor_result->proposals+j,st_brain_show);
        r=story_accept_proposals(&next,book.duration,sensor_result->proposals,skip,sensor_result->count,(int)threshold);
        free(skip);
    }
    if(r.accepted){
        int selected=id==6538?story_row(&next,sensor_result->proposals[i].ms):story_row(&next,st_now());
        if(!st_commit(h,&next,selected)){st_sensor_status(h,L"Could not save locally. Your original scenes are unchanged.");return;}
    }else st_sensor_list(h);
    WCHAR status[160];swprintf(status,160,L"%d accepted · %d left out (128-cue limit) · %d skipped (existing cues) · %d invalid",
        r.accepted,r.full,r.existing,r.invalid);st_sensor_status(h,status);
}
