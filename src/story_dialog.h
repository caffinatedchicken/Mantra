// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// UI thread owns the editable copy. Only a fully prepared immutable snapshot
// crosses the render lock. Hold neither the book nor audio lock during I/O.
static HWND story_window;
static void st_sensor_stop(int wait);
static void st_sensor_poll(void);
static void st_sensor_list(HWND h);
static void st_hear_poll(void);
static StoryCatalog library_tracks;
static StoryTimeline score_edit;
static StoryPlan *preparing;
static HANDLE score_worker;
static unsigned score_generation;
static int score_ok,score_error;
static const WCHAR *const moods[]={L"Peaceful",L"Curious",L"Tense",L"Sad",L"Triumphant",L"Uneasy"};
static const WCHAR *const styles[]={L"Ambient",L"Orchestral",L"Acoustic",L"Electronic",L"Percussion"};
static const WCHAR *const profiles[]={L"Immersive",L"Ambient",L"Dark",L"Custom"};
static const WCHAR *const active_names[]={L"StoryActiveMusic",L"StoryActiveBed",L"StoryActiveDuck",L"StoryActiveMatch"};
static const WCHAR *const level_names[]={L"StoryMusic",L"StoryBed",L"StoryDuck",L"StoryMatch"};
static const int profile_levels[][4]={{18,30,65,75},{0,30,60,75},{11,23,70,75}};
static DWORD WINAPI story_worker(void *arg){
    story_prepare((StoryPlan*)arg,story_decode);
    return 0;
}
static void story_publish(StoryPlan *next){
    AcquireSRWLockExclusive(&book.storyLock);
    StoryPlan *old=book.score;
    book.score=next;
    book.levels=score_edit.levels;
    ReleaseSRWLockExclusive(&book.storyLock);
    story_free(old);
}
static void story_schedule(void){
    if(book.score || score_worker || !score_ok || !score_edit.levels.enabled || !score_edit.count)return;
    preparing=calloc(1,sizeof(*preparing));
    if(preparing){
        preparing->timeline=score_edit;
        preparing->catalog=library_tracks;
        preparing->generation=score_generation;
        score_worker=CreateThread(NULL,0,story_worker,preparing,0,NULL);
    }
    if(!score_worker){story_free(preparing);preparing=NULL;score_error=1;}
}
static void story_apply(void){
    ++score_generation;score_error=0;
    story_publish(NULL);
    story_schedule();
}
static void story_close(void){
    if(story_window)DestroyWindow(story_window);
    st_sensor_stop(1);
    if(score_worker){
        WaitForSingleObject(score_worker,INFINITE);
        CloseHandle(score_worker);score_worker=NULL;
        story_free(preparing);preparing=NULL;
    }
    story_publish(NULL);score_ok=score_error=0;
    memset(&score_edit,0,sizeof(score_edit));
    memset(&library_tracks,0,sizeof(library_tracks));
}
static int story_reload(void){
    StoryTimeline s={0};
    s.levels=score_edit.levels;
    StoryCatalog *c=calloc(1,sizeof(*c));
    int ok=c && story_read(book.identity,book.duration,c,&s);
    if(ok){library_tracks=*c;score_edit=s;score_ok=1;}
    free(c);return ok;
}
static void story_open_book(HWND h){
    book_enable(h,6136,book.identity[0]!=0);
    score_edit.levels=(StoryLevels){book_choice(L"StoryEnabled",2,0),book_choice(active_names[0],101,18),
        book_choice(active_names[1],101,30),book_choice(active_names[2],101,65),book_choice(active_names[3],101,75)};
    if(score_edit.levels.enabled && book.identity[0] && story_reload()){
        story_apply();
    }
}
static const WCHAR *story_track_name(int id){
    int i=story_find(&library_tracks,id);
    return i>=0?library_tracks.tracks[i].name:id?L"Missing":L"—";
}
static void story_update(HWND h,unsigned at){
    st_sensor_poll();
    if(score_worker && WaitForSingleObject(score_worker,0)==WAIT_OBJECT_0){
        CloseHandle(score_worker);score_worker=NULL;
        StoryPlan *done=preparing;preparing=NULL;
        if(done->generation==score_generation)story_publish(done);
        else{
            // The editor changed during decode. Only queue the latest revision.
            story_free(done);
            story_schedule();
        }
    }
    WCHAR text[200];
    int row=story_row(&score_edit,at);
    StoryCue *q=row>=0?score_edit.cues+row:NULL;
    const WCHAR *status=!book.identity[0]?L"Edition unavailable":!score_edit.levels.enabled?L"Off":
        !score_ok?L"Library unavailable":score_error?L"Preparation failed":score_worker?L"Preparing":
        !score_edit.count?L"No scenes":book.score && book.score->missing?L"Some clips unavailable":L"Ready";
    if(q)swprintf(text,200,L"%ls  ·  %ls  /  %ls  ·  %ls  +  %ls",status,world_names[q->tags.place],
        moods[q->tags.mood],story_track_name(q->music),story_track_name(q->bed));
    else swprintf(text,200,L"%ls  ·  Narration only",status);
    book_label(h,6137,text);
    if(story_window)book_label(story_window,6502,text);
}
static int st_sel(HWND h,int id){return (int)SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0);}
static void st_pick(HWND h,int id,int i){SendDlgItemMessageW(h,id,CB_SETCURSEL,i,0);}
static int st_track(HWND h,int id){
    int row=st_sel(h,id);
    return row>0?(int)SendDlgItemMessageW(h,id,CB_GETITEMDATA,row,0):0;
}
static void st_tracks(HWND h,int id,int selected){
    HWND box=GetDlgItem(h,id);
    SendMessageW(box,CB_RESETCONTENT,0,0);
    SendMessageW(box,CB_ADDSTRING,0,(LPARAM)(id==6513?L"No music":L"No extra clip"));
    SendMessageW(box,CB_SETCURSEL,0,0);
    SendMessageW(box,CB_SETDROPPEDWIDTH,340,0);
    for(int i=0;i<library_tracks.count;i++){
        StoryTrack *t=library_tracks.tracks+i;
        if(t->bed!=(id==6515))continue;
        WCHAR label[132];
        swprintf(label,132,L"%ls  ·  %us  ·  %ls  ·  %d scenes",t->name,t->frames/CLIP_RATE,moods[t->tags.mood],t->uses);
        LRESULT r=SendMessageW(box,CB_ADDSTRING,0,(LPARAM)label);
        SendMessageW(box,CB_SETITEMDATA,r,t->id);
        if(t->id==selected)SendMessageW(box,CB_SETCURSEL,r,0);
    }
}
static int st_slider(HWND h,int id,int output,int set){
    if(set>=0)SendDlgItemMessageW(h,id,TBM_SETPOS,TRUE,set);
    int val=(int)SendDlgItemMessageW(h,id,TBM_GETPOS,0,0);
    WCHAR text[12];swprintf(text,12,L"%d%%",val);
    SetDlgItemTextW(h,output,text);return val;
}
static void story_levels(HWND h,int profile){
    int v[4];
    for(int i=0;i<4;i++){
        int n=profile<0?-1:profile<3?profile_levels[profile][i]:(int)book_choice(level_names[i],101,profile_levels[0][i]);
        v[i]=st_slider(h,6521+i,6532+i,n);
        book_save_choice(active_names[i],v[i]);
    }
    score_edit.levels=(StoryLevels){score_edit.levels.enabled,v[0],v[1],v[2],v[3]};
    AcquireSRWLockExclusive(&book.storyLock);book.levels=score_edit.levels;ReleaseSRWLockExclusive(&book.storyLock);
}
static unsigned st_now(void){
    AcquireSRWLockShared(&book.lock);unsigned ms=book.position;ReleaseSRWLockShared(&book.lock);
    return ms;
}
// Keep the exact millisecond on an accepted cue, including when Match music
// and Save scene are used. Manual seconds and colon-separated times still work.
static void st_time(WCHAR *s,unsigned ms){
    if(ms%1000)swprintf(s,24,L"%02u:%02u:%02u.%03u",ms/3600000,ms/60000%60,ms/1000%60,ms%1000);
    else book_time(s,ms/1000);
}
static int st_parse_time(const WCHAR *s,unsigned *ms){
    uint64_t total=0;unsigned parts=0;
    while(parts<3){
        unsigned n=0,k=0;while(*s>=L'0' && *s<=L'9'){if(++k>7)return 0;n=n*10+(*s++-L'0');}
        if(!k || (parts && (k!=2 || n>=60)))return 0;
        total=total*60+n;parts++;
        if(*s!=L':')break;
        if(parts==3)return 0;
        s++;
    }
    total*=1000;
    if(*s==L'.'){
        s++;for(unsigned i=100;i;i/=10){if(*s<L'0' || *s>L'9')return 0;total+=i*(*s++-L'0');}
    }
    if(*s || total>UINT_MAX)return 0;
    *ms=(unsigned)total;return 1;
}
static void st_show(HWND h,int row){
    StoryCue q=row>=0?score_edit.cues[row]:(StoryCue){st_now(),{WP_FOREST,0,40,0},0,0};
    WCHAR time[24];st_time(time,q.ms);SetDlgItemTextW(h,6507,time);
    st_pick(h,6508,q.tags.place);st_pick(h,6509,q.tags.mood);st_pick(h,6510,q.tags.style);
    st_slider(h,6511,6531,q.tags.energy);
    st_tracks(h,6513,q.music);st_tracks(h,6515,q.bed);
    book_enable(h,6504,row>=0);book_enable(h,6505,row>=0);
}
static void st_list(HWND h,int selected){
    HWND box=GetDlgItem(h,6503);
    SendMessageW(box,LB_RESETCONTENT,0,0);
    for(int i=0;i<score_edit.count;i++){
        WCHAR time[24],line[145];
        StoryCue q=score_edit.cues[i];st_time(time,q.ms);
        swprintf(line,145,L"%ls    %ls  ·  %ls  ·  %ls",time,world_names[q.tags.place],moods[q.tags.mood],story_track_name(q.music));
        SendMessageW(box,LB_ADDSTRING,0,(LPARAM)line);
    }
    SendMessageW(box,LB_SETCURSEL,selected,0);
    st_show(h,selected);
}
static void st_info(HWND h,const WCHAR *s){SetDlgItemTextW(h,6525,s);}
static int st_commit(HWND h,StoryTimeline *next,int row){
    if(!story_write(book.identity,book.duration,next)){st_info(h,L"Could not save locally. Your original scenes are unchanged.");return 0;}
    score_edit=*next;
    story_reload();
    story_apply();st_list(h,row);st_sensor_list(h);
    st_info(h,score_edit.levels.enabled?L"Timeline saved on this computer.":L"Saved. Turn on Enable soundtrack to hear the scene.");
    return 1;
}
#include "story_sensor_dialog.h"
#include "story_hearing_dialog.h"
static INT_PTR CALLBACK story_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        story_window=h;theme_dialog(h);
        chant_choices(h,6508,world_names,WP_COUNT);
        chant_choices(h,6509,moods,ST_MOODS);chant_choices(h,6510,styles,ST_STYLES);
        chant_choices(h,6519,profiles,4);
        SendDlgItemMessageW(h,6507,EM_SETLIMITTEXT,18,0);
        CheckDlgButton(h,6501,score_edit.levels.enabled?BST_CHECKED:BST_UNCHECKED);
        StoryLevels l=score_edit.levels;
        int v[]={l.music,l.bed,l.duck,l.threshold};
        for(int i=0;i<4;i++)st_slider(h,6521+i,6532+i,v[i]);
        int preset=0;
        while(preset<3 && memcmp(v,profile_levels[preset],sizeof(v)))preset++;
        st_pick(h,6519,preset);
        st_list(h,story_row(&score_edit,st_now()));
        st_info(h,L"Set a time in HH:MM:SS and save. Saving at an existing time replaces that scene.");
        SetDlgItemInt(h,6540,85,FALSE);SendDlgItemMessageW(h,6540,EM_SETLIMITTEXT,3,0);
        const WCHAR *episodes[]={L"30 min",L"1 hour",L"Rest of book"};
        chant_choices(h,6563,episodes,3);SendDlgItemMessageW(h,6563,CB_SETCURSEL,book_choice(L"HearingEpisode",3,0),0);
        hearing_seen=0;st_brain_show=0;st_sensor_list(h);st_hear_poll();SetTimer(h,1,100,NULL);
        return TRUE;
    }
    if(msg==WM_DESTROY){KillTimer(h,1);story_window=NULL;st_sensor_stop(0);return TRUE;}
    if(msg==WM_TIMER && wp==1){st_sensor_poll();st_hear_poll();return TRUE;}
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && (note->idFrom==6511 || (note->idFrom>=6521 && note->idFrom<=6524)))
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_HSCROLL && lp){
        if(GetDlgCtrlID((HWND)lp)==6511)st_slider(h,6511,6531,-1);
        else{story_levels(h,-1);st_pick(h,6519,3);}
        return TRUE;
    }
    if(msg!=WM_COMMAND || !book_ready)return FALSE;
    int row=(int)SendDlgItemMessageW(h,6503,LB_GETCURSEL,0,0);
    int id=LOWORD(wp);
    if((id>=6545 && id<=6548)||id==6562){st_hear_action(h,id);return TRUE;}
    if(id==6569||(id>=6536 && id<=6544 && id!=6540 && id!=6542)){st_sensor_action(h,id);return TRUE;}
    StoryTags tags={st_sel(h,6508),st_sel(h,6509),st_slider(h,6511,6531,-1),st_sel(h,6510)};
    switch(id){
    case 6501:
        score_edit.levels.enabled=IsDlgButtonChecked(h,6501)==BST_CHECKED;
        book_save_choice(L"StoryEnabled",score_edit.levels.enabled);
        story_apply();return TRUE;
    case 6503:
        if(HIWORD(wp)==LBN_SELCHANGE && row>=0)st_show(h,row);
        return TRUE;
    case 6504:
        if(row>=0)book_seek(book_window,(int)score_edit.cues[row].ms,FALSE);
        return TRUE;
    case 6505:
        if(row>=0){
            StoryTimeline next=score_edit;next.count--;
            memmove(next.cues+row,next.cues+row+1,(next.count-row)*sizeof(StoryCue));
            st_commit(h,&next,row<next.count?row:next.count-1);
        }
        return TRUE;
    case 6506:
        SendDlgItemMessageW(h,6503,LB_SETCURSEL,-1,0);st_show(h,-1);return TRUE;
    case 6512:case 6518:{
        WCHAR time[24];GetDlgItemTextW(h,6507,time,24);
        unsigned ms;
        if(!st_parse_time(time,&ms) || ms>=book.duration){st_info(h,L"Enter a time inside this book, for example 00:01:30.");return TRUE;}
        StoryTimeline next=score_edit;
        StoryCue q={ms,tags,st_track(h,6513),st_track(h,6515)};
        int i=story_put(&next,q,book.duration);
        if(i<0){st_info(h,L"Check scene tags and the 128-scene limit.");return TRUE;}
        if(id==6518){st_commit(h,&next,i);return TRUE;}
        unsigned span=(i+1<next.count?next.cues[i+1].ms:book.duration)-q.ms;
        int score=0,match=story_match(&library_tracks,tags,span,i?next.cues[i-1].music:0,next.levels.threshold,&score);
        if(match)st_tracks(h,6513,match);
        WCHAR text[160];
        swprintf(text,160,match?L"Local match %d%%  ·  Save scene to use it.":L"Best match %d%%. No change. Pick a track, import one or lower Min. match.",score);
        st_info(h,text);return TRUE;
    }
    case 6514:case 6516:{
        if(library_tracks.count>=ST_TRACKS){st_info(h,L"Local test library full (256 tracks).");return TRUE;}
        StoryTrack track={0};track.tags=tags;track.bed=id==6516;
        ClipDialog d={0};d.story=&track;
        if(DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5760),h,clip_dialog,(LPARAM)&d)==IDOK && IsWindow(h)){
            if(!story_reload()){st_info(h,L"Imported. Could not refresh the catalogue.");return TRUE;}
            for(int i=0;i<library_tracks.count;i++)if(!wcscmp(library_tracks.tracks[i].name,d.name))
                st_tracks(h,id-1,library_tracks.tracks[i].id);
            st_sensor_list(h);
            st_info(h,L"Added to the shared local library. Save scene to use this clip.");
        }
        return TRUE;
    }
    case 6517:st_pick(h,6508,WP_SILENCE);st_pick(h,6513,0);st_pick(h,6515,0);return TRUE;
    case 6519:if(HIWORD(wp)==CBN_SELCHANGE)story_levels(h,st_sel(h,6519));return TRUE;
    case 6520:
        for(int i=0;i<4;i++)book_save_choice(level_names[i],st_slider(h,6521+i,6532+i,-1));
        st_pick(h,6519,3);st_info(h,L"Custom mix saved for reuse across books.");return TRUE;
    }
    return FALSE;
}
static void story_open(HWND owner){
    if(story_window){SetForegroundWindow(story_window);return;}
    if(!score_ok){
        if(!story_reload()){book_label(owner,6137,L"Story Engine · Local storage unavailable.");return;}
        story_apply();
    }
    HWND h=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6500),owner,story_dialog,0);
    if(h)ShowWindow(h,SW_SHOW);
}
