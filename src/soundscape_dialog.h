/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "soundscape.h"
#include "scene_clip_dialog.h"

static HWND scene_window,scene_music_window;
static ScenePlayer scene_player;
static HANDLE scene_thread;
static LONG scene_last_second;
// An explicitly selected or customised mix is always intentional.
static BOOL scene_startup_mix;
static const wchar_t scene_key[]=L"Software\\MANTRA\\Soundscapes\\MixesV1";
static void scene_status(HWND h,const wchar_t *message){SetDlgItemTextW(h,5705,message);}
static void scene_music_display(const SceneMix *mix){
    if(!scene_music_window)return;
    for(int i=SC_MONK;i<SC_COUNT;i++){
        int id=5910+i-SC_MONK,v=mix->value[i];
        SendDlgItemMessageW(scene_music_window,id,TBM_SETPOS,TRUE,v);
        wchar_t value[24];
        swprintf(value,24,i<SC_SUB?L"%d%%":v>0?L"+%d dB":L"%d dB",v);
        SetDlgItemTextW(scene_music_window,id+20,value);
    }
}
static void scene_controls(HWND h,SceneMix mix,BOOL restart);
#include "chant_dialog.h"
static void scene_controls(HWND h,SceneMix mix,BOOL restart){
    scene_startup_mix=FALSE;
    SceneClip replacement={0};
    BOOL change=wcscmp(mix.clip,scene_player.mix.clip)!=0;
    if(change && mix.clip[0] && !clip_library_load(mix.clip,&replacement)){
        memset(mix.clip,0,sizeof(mix.clip));
        SetDlgItemTextW(h,5752,L"Clip unavailable. Other layers remain available.");
    }else if(change || restart){
        SetDlgItemTextW(h,5752,mix.clip[0]?L"Loop fade is capped at half the clip length.":L"Choose a saved clip to loop it with this mix.");
    }
    if(change || restart){
        LRESULT row=mix.clip[0]?SendDlgItemMessageW(h,5750,CB_FINDSTRINGEXACT,-1,(LPARAM)mix.clip):0;
        if(row==CB_ERR)row=SendDlgItemMessageW(h,5750,CB_ADDSTRING,0,(LPARAM)mix.clip);
        SendDlgItemMessageW(h,5750,CB_SETCURSEL,row,0);
    }
    int16_t *old=NULL;
    AcquireSRWLockExclusive(&scene_player.lock);
    if(change){
        old=scene_player.clip.pcm;
        scene_player.clip=replacement;
        scene_player.clip_revision++;
    }
    if(restart){
        scene_player.revision++;
        scene_last_second=-1;
        InterlockedExchange(&scene_player.elapsed,0);
    }
    scene_player.mix=mix;
    ReleaseSRWLockExclusive(&scene_player.lock);
    free(old);
    scene_music_display(&mix);
    chant_display(&mix.chant);
    for(int i=0;i<SC_MONK;i++){
        int v=mix.value[i];
        SendDlgItemMessageW(h,5710+i,TBM_SETPOS,TRUE,v);
        wchar_t value[32];
        if(i==SC_FADE)swprintf(value,32,L"%d.%d s",v/10,v%10);
        else if(i==SC_DELTA)swprintf(value,32,L"%d.%02d Hz",v/100,v%100);
        else swprintf(value,32,i==SC_BASE?L"%d Hz":L"%d%%",v);
        SetDlgItemTextW(h,5730+i,value);
    }
    SendDlgItemMessageW(h,5704,CB_SETCURSEL,mix.colour,0);
    SendDlgItemMessageW(h,5706,CB_SETCURSEL,mix.program,0);
    SetDlgItemTextW(h,5707,mix.program?L"Levels set each layer's maximum. The last part fades out.":L"Continuous mix. Choose a timeline to vary the layers.");

}
static BOOL scene_read(const wchar_t *name,SceneMix *mix){
    BYTE data[sizeof(*mix)];DWORD size=sizeof(data);
    return RegGetValueW(HKEY_CURRENT_USER,scene_key,name,RRF_RT_REG_BINARY,NULL,data,&size)==ERROR_SUCCESS &&
           scene_decode(mix,data,size);
}
static BOOL scene_name(const wchar_t *name){
    size_t n=wcslen(name);
    if(!n || n>48 || name[0]==' ' || name[n-1]==' ' || !_wcsicmp(name,L"At Anchor") || !_wcsicmp(name,L"Stone Hall") ||
       !_wcsicmp(name,L"The Sacred Grove") || !_wcsicmp(name,L"The Sunken Abbey") || !_wcsicmp(name,L"Chakra Meditation"))return FALSE;
    for(size_t i=0;i<n;i++)if(name[i]<32)return FALSE;
    return TRUE;
}
static void scene_save(HWND h,HWND combo){
    wchar_t name[50];
    GetWindowTextW(combo,name,ARRAYSIZE(name));
    if(!scene_name(name)){
        MessageBoxW(h,L"Type a custom name in the preset field first.",L"Soundscapes",MB_OK);SetFocus(combo);return;
    }
    int row=(int)SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)name);
    if(row>=0 && MessageBoxW(h,L"Replace this local mix?",L"Soundscapes",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    SceneMix mix=scene_player.mix;
    if(RegSetKeyValueW(HKEY_CURRENT_USER,scene_key,name,REG_BINARY,&mix,sizeof(mix))!=ERROR_SUCCESS){
        MessageBoxW(h,L"Could not save this mix.",L"Soundscapes",MB_OK);return;
    }
    if(row<0)row=(int)SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name);
    SendMessageW(combo,CB_SETCURSEL,row,0);
}
static void scene_stop(void){
    if(!scene_thread)return;
    SetEvent(scene_player.stop);
    WaitForSingleObject(scene_thread,INFINITE);
    CloseHandle(scene_thread);CloseHandle(scene_player.stop);
    scene_thread=scene_player.stop=NULL;
    KillTimer(scene_window,1);scene_last_second=-1;
    SetDlgItemTextW(scene_window,5701,L"Start");
    scene_status(scene_window,L"Stopped");
}
static void scene_start(HWND h){
    if(!job.shared && thread && WaitForSingleObject(thread,0)==WAIT_TIMEOUT){
        scene_status(h,L"Music is Exclusive. Stop music or select WASAPI Shared.");return;
    }
    const wchar_t *device=selected_endpoint();
    if(!device || wcslen(device)>=ARRAYSIZE(scene_player.device)){
        scene_status(h,L"Choose an output device in the Audio menu.");return;
    }
    scene_last_second=-1;
    InterlockedExchange(&scene_player.elapsed,0);
    InterlockedExchange(&scene_player.chant_slot,0);
    wcscpy(scene_player.device,device);
    scene_player.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(scene_player.stop)scene_thread=CreateThread(NULL,0,play_scene,&scene_player,0,NULL);
    if(!scene_thread){
        if(scene_player.stop)CloseHandle(scene_player.stop);
        scene_player.stop=NULL;
        scene_status(h,L"Could not start Soundscapes.");return;
    }
    if(!SetTimer(h,1,200,NULL)){scene_stop();scene_status(h,L"Could not monitor audio output.");return;}
    SetDlgItemTextW(h,5701,L"Stop");
    scene_status(h,L"Opening selected output…");
}
static INT_PTR CALLBACK scene_music_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        scene_music_window=h;
        theme_dialog(h);
        for(int i=SC_MONK;i<SC_COUNT;i++)
            SendDlgItemMessageW(h,5910+i-SC_MONK,TBM_SETRANGE,FALSE,MAKELONG(scene_min(i),scene_max(i)));
        scene_music_display(&scene_player.mix);
        return TRUE;
    }
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=5910 && note->idFrom<5910+SC_COUNT-SC_MONK)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_HSCROLL && lp){
        int i=SC_MONK+GetDlgCtrlID((HWND)lp)-5910;
        if(i<SC_MONK || i>=SC_COUNT)return FALSE;
        SceneMix mix=scene_player.mix;
        mix.value[i]=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
        if(scene_valid(&mix))scene_controls(scene_window,mix,FALSE);
        return TRUE;
    }
    if(msg==WM_COMMAND && (LOWORD(wp)==5950 || LOWORD(wp)==5951)){
        SceneMix mix=scene_player.mix;
        if(LOWORD(wp)==5950){mix.value[SC_SUB]=4;mix.value[SC_BASS]=6;}
        else for(int i=SC_SUB;i<SC_COUNT;i++)mix.value[i]=0;
        scene_controls(scene_window,mix,FALSE);
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_DESTROY)scene_music_window=NULL;
    return FALSE;
}
static INT_PTR CALLBACK scene_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    HWND combo=GetDlgItem(h,5702);
    switch(msg){
    case WM_INITDIALOG:{
        scene_window=h;
        theme_dialog(h);
        SendMessageW(combo,CB_LIMITTEXT,48,0);
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)L"At Anchor");
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)L"Stone Hall");
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)L"The Sacred Grove");
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)L"The Sunken Abbey");
        SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)L"Chakra Meditation");
        SendDlgItemMessageW(h,5706,CB_ADDSTRING,0,(LPARAM)L"Steady");
        SendDlgItemMessageW(h,5706,CB_ADDSTRING,0,(LPARAM)L"Forest to rain  ·  45 min");
        SendDlgItemMessageW(h,5706,CB_ADDSTRING,0,(LPARAM)L"Forest to rain  ·  90 s preview");
        HKEY key;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,scene_key,0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS){
            for(DWORD i=0;;i++){
                wchar_t name[50];DWORD count=ARRAYSIZE(name);
                LONG result=RegEnumValueW(key,i,name,&count,NULL,NULL,NULL,NULL);
                if(result==ERROR_MORE_DATA)continue;
                if(result!=ERROR_SUCCESS)break;
                SceneMix saved;
                if(scene_name(name) && scene_read(name,&saved))SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name);
            }
            RegCloseKey(key);
        }
        SendMessageW(combo,CB_SETCURSEL,0,0);
        for(int i=0;i<SC_MONK;i++)
            SendDlgItemMessageW(h,5710+i,TBM_SETRANGE,FALSE,MAKELONG(scene_min(i),scene_max(i)));
        SendDlgItemMessageW(h,5704,CB_ADDSTRING,0,(LPARAM)L"Pink");
        SendDlgItemMessageW(h,5704,CB_ADDSTRING,0,(LPARAM)L"Brown");
        SendDlgItemMessageW(h,5704,CB_ADDSTRING,0,(LPARAM)L"White");
        SendDlgItemMessageW(h,5750,CB_ADDSTRING,0,(LPARAM)L"No clip");
        clip_library_list(GetDlgItem(h,5750));
        scene_controls(h,at_anchor,TRUE);
        scene_startup_mix=TRUE;
        return TRUE;
    }
    case WM_TIMER:
        if(scene_thread && WaitForSingleObject(scene_thread,0)==WAIT_OBJECT_0){
            DWORD result=0;GetExitCodeThread(scene_thread,&result);
            scene_stop();
            if(result==S_FALSE){scene_status(h,L"Timeline complete  ·  Press Start to replay");return TRUE;}
            wchar_t message[96];
            swprintf(message,96,L"Shared output unavailable (0x%08lX). Check Audio.",result);
            scene_status(h,message);
        }else if(scene_thread && InterlockedCompareExchange(&scene_player.running,0,0)){
            LONG elapsed=InterlockedCompareExchange(&scene_player.elapsed,0,0);
            int duration=scene_seconds[scene_player.mix.program];
            if(!duration)elapsed=0;
            if(elapsed==scene_last_second)return TRUE;
            scene_last_second=elapsed;
            if(!duration)scene_status(h,L"Playing locally  ·  WASAPI Shared");
            else{
                int minute=(int)(45*elapsed/duration);
                const wchar_t *stage=minute<10?L"Forest":minute<20?L"Rainfall":
                    minute<30?L"Thunder & hair scratch":minute<40?L"Window rain":L"Fading out";
                wchar_t label[128];
                swprintf(label,128,L"Playing locally  ·  %ls  ·  %02ld:%02ld / %02d:%02d",
                         stage,elapsed/60,elapsed%60,duration/60,duration%60);
                scene_status(h,label);
            }
        }
        return TRUE;
    case WM_NOTIFY:{
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=5710 && note->idFrom<5710+SC_MONK)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
        break;
    }
    case WM_HSCROLL:
        if(lp){
            int i=GetDlgCtrlID((HWND)lp)-5710;
            if(i<0 || i>=SC_MONK)return FALSE;
            SceneMix mix=scene_player.mix;
            mix.value[i]=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
            BOOL keepStartup=scene_startup_mix && i==SC_MASTER;
            if(scene_valid(&mix))scene_controls(h,mix,FALSE);
            scene_startup_mix=keepStartup;
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if(LOWORD(wp)==5702 && HIWORD(wp)==CBN_EDITCHANGE)scene_startup_mix=FALSE;
        if(LOWORD(wp)==5756){world_open(h);return TRUE;}
        if(LOWORD(wp)==5755){
            HWND panel=chant_window;
            if(!panel)panel=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6000),h,chant_dialog,0);
            if(panel){ShowWindow(panel,SW_RESTORE);SetForegroundWindow(panel);}
            else MessageBoxW(h,L"Could not open Mantras.",L"Soundscapes",MB_OK);
            return TRUE;
        }
        if(LOWORD(wp)==5754){
            HWND panel=scene_music_window;
            if(!panel)panel=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5900),h,scene_music_dialog,0);
            if(panel){ShowWindow(panel,SW_RESTORE);SetForegroundWindow(panel);}
            else MessageBoxW(h,L"Could not open Music & EQ.",L"Soundscapes",MB_OK);
            return TRUE;
        }
        if(LOWORD(wp)==5753){scene_export_open(h,&scene_player);return TRUE;}
        if(LOWORD(wp)==5751){
            ClipDialog d={0};
            if(DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5760),h,clip_dialog,(LPARAM)&d)==IDOK && IsWindow(h)){
                SceneMix mix=scene_player.mix;
                memset(mix.clip,0,sizeof(mix.clip));wcscpy(mix.clip,d.name);
                scene_controls(h,mix,FALSE);
            }
            return TRUE;
        }
        if(LOWORD(wp)==5750 && HIWORD(wp)==CBN_SELCHANGE){
            int row=(int)SendDlgItemMessageW(h,5750,CB_GETCURSEL,0,0);
            if(row==CB_ERR)return FALSE;
            SceneMix mix=scene_player.mix;
            memset(mix.clip,0,sizeof(mix.clip));
            if(row)SendDlgItemMessageW(h,5750,CB_GETLBTEXT,row,(LPARAM)mix.clip);
            scene_controls(h,mix,FALSE);return TRUE;
        }
        if(LOWORD(wp)==5701){
            if(scene_thread)scene_stop();else scene_start(h);
            return TRUE;
        }
        if(LOWORD(wp)==5703){scene_startup_mix=FALSE;scene_save(h,combo);return TRUE;}
        if(LOWORD(wp)==5706 && HIWORD(wp)==CBN_SELCHANGE){
            SceneMix mix=scene_player.mix;
            mix.program=(int)SendDlgItemMessageW(h,5706,CB_GETCURSEL,0,0);
            if(scene_valid(&mix))scene_controls(h,mix,TRUE);
            return TRUE;
        }
        if(LOWORD(wp)==5704 && HIWORD(wp)==CBN_SELCHANGE){
            SceneMix mix=scene_player.mix;
            mix.colour=(int)SendDlgItemMessageW(h,5704,CB_GETCURSEL,0,0);
            if(scene_valid(&mix))scene_controls(h,mix,FALSE);
            return TRUE;
        }
        if(LOWORD(wp)==5702 && HIWORD(wp)==CBN_SELCHANGE){
            int row=(int)SendMessageW(combo,CB_GETCURSEL,0,0);
            if(row==CB_ERR)return FALSE;
            SceneMix mix=row==0?at_anchor:row==1?stone_hall:row==2?sacred_grove:row==3?sunken_abbey:chakra_meditation;
            if(row>=5){
                wchar_t name[50];
                SendMessageW(combo,CB_GETLBTEXT,row,(LPARAM)name);
                if(!scene_read(name,&mix)){MessageBoxW(h,L"Invalid or missing mix.",L"Soundscapes",MB_OK);return TRUE;}
            }
            scene_controls(h,mix,TRUE);world_reset();return TRUE;
        }
        if(LOWORD(wp)==IDCANCEL){DestroyWindow(h);return TRUE;}
        break;
    case WM_CLOSE:DestroyWindow(h);return TRUE;
    case WM_DESTROY:
        scene_stop();
        free(scene_player.clip.pcm);scene_player.clip=(SceneClip){0};
        scene_player.mix.clip[0]=0;
        scene_window=NULL;world_reset();return TRUE;
    }
    return FALSE;
}
static void open_scene(HWND owner){
    if(scene_window){ShowWindow(scene_window,SW_RESTORE);SetForegroundWindow(scene_window);return;}
    HWND h=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5700),owner,scene_dialog,0);
    if(h)ShowWindow(h,SW_SHOW);
    else MessageBoxW(owner,L"Could not open Soundscapes.",L"MANTRA",MB_OK);
}
