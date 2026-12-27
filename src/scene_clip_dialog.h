/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
typedef struct {
    ClipImport input;
    ScenePlayer player;
    HANDLE worker,playback;
    BOOL save;
    struct StoryTrack *story;
    WCHAR name[CLIP_NAME];
} ClipDialog;

static void clip_stop_preview(HWND h,ClipDialog *d){
    if(!d->playback)return;
    SetEvent(d->player.stop);
    WaitForSingleObject(d->playback,INFINITE);
    CloseHandle(d->playback);CloseHandle(d->player.stop);
    d->playback=d->player.stop=NULL;
    SetDlgItemTextW(h,5766,L"Preview");
}
static void clip_finish(HWND h,ClipDialog *d){
    if(d->save){
        if(!clip_library_save(d->name,&d->input)){
            SetDlgItemTextW(h,5768,L"Could not save. Choose a unique clip name and check local storage.");return;
        }
        EndDialog(h,IDOK);return;
    }
    const wchar_t *device=selected_endpoint();
    if(!device || wcslen(device)>=ARRAYSIZE(d->player.device) ||
       (!job.shared && thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT)){
        SetDlgItemTextW(h,5768,L"Select a Shared output or stop Exclusive music first.");return;
    }
    d->player.preview=TRUE;
    d->player.mix=at_anchor;
    d->player.clip=d->input.clip;
    wcscpy(d->player.device,device);
    d->player.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(d->player.stop)d->playback=CreateThread(NULL,0,play_scene,&d->player,0,NULL);
    if(!d->playback){
        if(d->player.stop)CloseHandle(d->player.stop);
        d->player.stop=NULL;
        SetDlgItemTextW(h,5768,L"Could not start preview.");return;
    }
    SetDlgItemTextW(h,5766,L"Stop preview");
    SetDlgItemTextW(h,5768,L"Previewing selection  ·  WASAPI Shared");
}
static void clip_begin(HWND h,ClipDialog *d,BOOL save){
    clip_stop_preview(h,d);
    d->save=save;
    GetDlgItemTextW(h,5765,d->name,CLIP_NAME);
    if(save && (!clip_name_valid(d->name) || !_wcsicmp(d->name,L"No clip"))){
        SetDlgItemTextW(h,5768,L"Enter a clip name without path or special characters.");return;
    }
    WCHAR path[MAX_PATH],start[20],end[20];
    GetDlgItemTextW(h,5761,path,MAX_PATH);
    GetDlgItemTextW(h,5763,start,20);GetDlgItemTextW(h,5764,end,20);
    int a=clip_seconds(start),b=clip_seconds(end);
    if(a<0 || b<=a || b-a>(d->story?STORY_SECONDS:CLIP_SECONDS)){
        SetDlgItemTextW(h,5768,d->story?L"Select an interval of 1–600 seconds inside the file.":L"Choose 1–120 seconds. Use HH:MM:SS, MM:SS or whole seconds.");return;
    }
    if(!shield_plain_local(path)){
        SetDlgItemTextW(h,5768,L"Choose a local file. URLs and network drives are blocked.");return;
    }
    ClipImport *input=&d->input;
    if(input->flac && !wcscmp(path,input->source) && input->start==a && input->end==b){
        clip_finish(h,d);return;
    }
    free(input->flac);free(input->clip.pcm);
    memset(input,0,sizeof(*input));
    input->story=d->story;
    wcscpy(input->source,path);input->start=a;input->end=b;
    input->cancel=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(input->cancel)d->worker=CreateThread(NULL,0,clip_convert,input,0,NULL);
    if(!d->worker){
        if(input->cancel)CloseHandle(input->cancel);
        input->cancel=NULL;
        SetDlgItemTextW(h,5768,L"Could not start the offline converter.");return;
    }
    for(int id=5761;id<=5767;id++)EnableWindow(GetDlgItem(h,id),FALSE);
    SetDlgItemTextW(h,5768,L"Preparing the selected audio in an offline sandbox…");
}
static INT_PTR CALLBACK clip_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    ClipDialog *d=(ClipDialog*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(h,DWLP_USER,lp);
        theme_dialog(h);
        if(((ClipDialog*)lp)->story){
            SetWindowTextW(h,L"MANTRA · Import soundtrack");
            SetDlgItemTextW(h,5769,L"HH:MM:SS  ·  max 10 min");
            SetDlgItemTextW(h,5770,L"Select an interval within the file. Import saves a separate local FLAC with the tags from the scene editor. Use only material you may reuse.");
        }
        SendDlgItemMessageW(h,5761,EM_SETLIMITTEXT,MAX_PATH-1,0);
        SendDlgItemMessageW(h,5763,EM_SETLIMITTEXT,12,0);
        SendDlgItemMessageW(h,5764,EM_SETLIMITTEXT,12,0);
        SendDlgItemMessageW(h,5765,EM_SETLIMITTEXT,CLIP_NAME-1,0);
        SetDlgItemTextW(h,5763,L"00:00:00");SetDlgItemTextW(h,5764,L"00:00:30");
        if(!SetTimer(h,1,100,NULL))EndDialog(h,IDCANCEL);
        return TRUE;
    }
    if(!d)return FALSE;
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){
        EndDialog(h,IDCANCEL);return TRUE;
    }
    if(msg==WM_DESTROY){
        KillTimer(h,1);
        if(d->worker){
            SetEvent(d->input.cancel);WaitForSingleObject(d->worker,INFINITE);
            CloseHandle(d->worker);CloseHandle(d->input.cancel);
        }
        clip_stop_preview(h,d);
        free(d->input.flac);free(d->input.clip.pcm);
        SetWindowLongPtrW(h,DWLP_USER,0);
        return TRUE;
    }
    if(msg==WM_TIMER){
        if(d->worker && WaitForSingleObject(d->worker,0)==WAIT_OBJECT_0){
            CloseHandle(d->worker);CloseHandle(d->input.cancel);
            d->worker=d->input.cancel=NULL;
            for(int id=5761;id<=5767;id++)EnableWindow(GetDlgItem(h,id),TRUE);
            if(d->input.error[0])SetDlgItemTextW(h,5768,d->input.error);
            else clip_finish(h,d);
        }else if(d->playback && WaitForSingleObject(d->playback,0)==WAIT_OBJECT_0){
            DWORD result=0;GetExitCodeThread(d->playback,&result);
            clip_stop_preview(h,d);
            SetDlgItemTextW(h,5768,result==S_FALSE?L"Preview complete.":L"Shared audio output unavailable.");
        }
        return TRUE;
    }
    if(msg!=WM_COMMAND || d->worker)return FALSE;
    switch(LOWORD(wp)){
    case 5762:{
        WCHAR path[MAX_PATH]={0};
        GetDlgItemTextW(h,5761,path,MAX_PATH);
        if(!shield_plain_local(path))path[0]=0;
        OPENFILENAMEW picker={0};picker.lStructSize=sizeof(picker);picker.hwndOwner=h;
        picker.lpstrFilter=L"Audio or video\0*.mp4;*.m4a;*.webm;*.mkv;*.flac;*.mp3;*.wav\0";
        picker.lpstrTitle=L"Choose local audio or video";
        picker.lpstrFile=path;picker.nMaxFile=MAX_PATH;
        picker.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_DONTADDTORECENT;
        if(shield_file_picker_mode(&picker,FALSE,FALSE,TRUE))SetDlgItemTextW(h,5761,path);
        return TRUE;
    }
    case 5766:
        if(d->playback){clip_stop_preview(h,d);SetDlgItemTextW(h,5768,L"Preview stopped.");}
        else clip_begin(h,d,FALSE);
        return TRUE;
    case 5767:clip_begin(h,d,TRUE);return TRUE;
    }
    return FALSE;
}
