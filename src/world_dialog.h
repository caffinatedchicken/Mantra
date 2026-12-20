/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "world_rules.h"
#include <limits.h>
static const WCHAR *const wf_sounds[W_SOUNDS]={
    L"",L"Nature · Howling wind",L"Nature · River",L"Nature · Waterfall",L"Nature · Forest",
    L"Nature · Leaves",L"Nature · Trail steps",L"Nature · Stone steps",L"Nature · Storm",L"Nature · Waves",
    L"Nature · Bird calls",L"Medieval · Tavern",L"Medieval · Fireplace",L"Medieval · Anvil",
    L"Medieval · Market",L"Medieval · Hooves",L"Medieval · Timber",L"Fantasy · Dragon breath",
    L"Fantasy · Roar",L"Fantasy · Portal",L"Fantasy · Crystal",L"Fantasy · Sprite",
    L"Horror · Whispers",L"Horror · Heartbeat",L"Horror · Chains",L"Horror · Door",L"Horror · Drone",
    L"Sci-fi · Starship",L"Sci-fi · Reactor",L"Sci-fi · Machinery",L"Sci-fi · City",L"Sci-fi · Alien",
    L"Urban · Refrigeration",L"Urban · Fluorescent",L"Urban · Cart",L"Urban · Ventilation",
    L"Urban · PA chime",L"Urban · Ruins",L"Sacred · Bell",L"Sacred · Singing bowl",
    L"Sacred · Drum",L"Sacred · Temple",L"Sacred · Chant",L"Nature · Drips"
};
enum { WF_MANUAL,WF_SMART,WF_TIME,WF_GENRE };
static const WCHAR wf_key[]=L"Software\\MANTRA\\Soundscapes\\Storyscapes";
static struct {
    int mode,slot;
    unsigned chapter;
    WorldRules rules;
    WorldMix manual;
    WorldMatch current;
    WCHAR status[96],key[96],text[WF_TEXT];
} wf;
static void wf_put(int id,int n){
    WCHAR label[20];
    if(id==W_FADE_IN || id==W_FADE_OUT)swprintf(label,20,L"%d.%d s",n/10,n%10);
    else if(id==W_PAN)swprintf(label,20,n?L"%+d":L"Centre",n);
    else swprintf(label,20,L"%d%%",n);
    SendDlgItemMessageW(world_window,6320+id,TBM_SETPOS,TRUE,n);
    SetDlgItemTextW(world_window,6340+id,label);
}
static const int wf_levels[][4]={{65,0,0,60},{52,28,40,58},{74,55,62,46},{86,74,80,40}};
static void wf_levels_show(const WorldMix *m){
    int i=0;
    for(;i<4;i++)if(m->atmos==wf_levels[i][0] && m->effects==wf_levels[i][1] &&
        m->score==wf_levels[i][2] && m->duck==wf_levels[i][3])break;
    SendDlgItemMessageW(world_window,6361,CB_SETCURSEL,i,0);
}
static void wf_display(void){
    HWND h=world_window;
    if(!h)return;
    WorldMix m=scene_player.mix.world;
    world_enable(&m);
    HWND list=GetDlgItem(h,6308);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    int first=-1,count=0;
    for(int i=0;i<WF_SLOTS;i++)if(m.layer[i].kind){
        if(first<0)first=i;
        WCHAR line[96];swprintf(line,96,L"%02d   %ls",i+1,wf_sounds[m.layer[i].kind]);
        int row=(int)SendMessageW(list,LB_ADDSTRING,0,(LPARAM)line);
        SendMessageW(list,LB_SETITEMDATA,row,i);
        ++count;
    }
    if(wf.slot<0 || !m.layer[wf.slot].kind)wf.slot=first;
    for(int i=0;i<count;i++)if(SendMessageW(list,LB_GETITEMDATA,i,0)==wf.slot)SendMessageW(list,LB_SETCURSEL,i,0);
    WorldLayer empty={0},*l=wf.slot<0?&empty:&m.layer[wf.slot];
    EnableWindow(GetDlgItem(h,6307),count<WF_SLOTS);
    EnableWindow(GetDlgItem(h,6309),wf.slot>=0);
    EnableWindow(GetDlgItem(h,6310),wf.slot>=0 && count<WF_SLOTS);
    EnableWindow(GetDlgItem(h,6312),wf.slot>=0);
    SendDlgItemMessageW(h,6312,CB_SETCURSEL,l->intermittent,0);
    SendDlgItemMessageW(h,6301,CB_SETCURSEL,wf.mode,0);
    for(int i=0;i<W_PARAMS;i++){
        EnableWindow(GetDlgItem(h,6320+i),wf.slot>=0);
        wf_put(i,l->v[i]);
    }
    wf_levels_show(&m);
    wf_put(9,m.atmos);wf_put(10,m.effects);wf_put(11,m.score);wf_put(12,m.duck);
    SetDlgItemTextW(h,6303,wf.status[0]?wf.status:L"Manual  ·  Choose a world or add layers");
    SetDlgItemTextW(h,6360,count==WF_SLOTS?L"12 layers in use. Remove a layer to make space.":
        scene_startup_mix?L"Your first world or layer fades out the startup ocean, noise and tones.":
        L"Start and Save mix in Soundscapes. Editing a layer switches to Manual.");
}
// Do this only for an actual scene choice. Opening the panel or waiting
// for a matching chapter must leave the startup mix playing as before.
static void wf_begin(void){
    if(!scene_startup_mix)return;
    SceneMix mix=scene_player.mix;
    mix.value[SC_OCEAN]=mix.value[SC_NOISE]=mix.value[SC_TONE]=0;
    scene_controls(scene_window,mix,FALSE);
    SetDlgItemTextW(scene_window,5702,L"");
}
static void wf_set(WorldMix m){
    if(!world_valid(&m))return;
    AcquireSRWLockExclusive(&scene_player.lock);
    scene_player.mix.world=m;
    ReleaseSRWLockExclusive(&scene_player.lock);
}
static void world_reset(void){
    wf.mode=WF_MANUAL;wf.status[0]=0;wf.slot=-1;
    wf_display();
}
static void wf_manual(WorldMix m){
    wf.mode=WF_MANUAL;wf.status[0]=0;
    wf_set(m);wf_display();
}
static void wf_apply(WorldMatch hit){
    if(hit.first==wf.current.first && hit.second==wf.current.second &&
       hit.weight==wf.current.weight && hit.blend==wf.current.blend)return;
    wf.current=hit;
    WorldMix m=wf.manual;
    if(hit.first>=0){
        wf_begin();
        memset(m.layer,0,sizeof(m.layer));
        world_profile(&m,hit.first,hit.weight);
        if(hit.second>=0)world_profile(&m,hit.second,hit.blend);
        swprintf(wf.status,96,L"%ls%ls%ls",world_names[hit.first],hit.second>=0?L"  +  ":L"",
                 hit.second>=0?world_names[hit.second]:L"");
    }else wcscpy(wf.status,L"No scene cue  ·  Keeping your mix");
    wf_set(m);wf_display();
}
static void world_follow(unsigned at){
    if(!scene_window || !book_thread || !book_ready)return;
    if(wf.mode==WF_TIME){wf_apply(wf_time(&wf.rules,at));return;}
    if(wf.mode!=WF_SMART)return;
    BookSpan span=book_span(book.chapter,book.count,book.duration,at);
    if(wf.chapter==span.row)return;
    wf.chapter=span.row;
    WorldMatch hit={-1,-1,0,0};
    // Reconstruct from the last unambiguous heading, even when seeking back.
    // Never use a future chapter or a slider preview.
    if(span.row<book.count)for(int i=(int)span.row;i>=0;i--){
        hit=wf_match(&wf.rules,book.title[i]);
        if(hit.first>=0)break;
    }
    wf_apply(hit);
}
static void world_end_book(void){
    if(!scene_window || (wf.mode!=WF_SMART && wf.mode!=WF_TIME))return;
    wf_set(wf.manual);
    if(wf.mode==WF_TIME)world_reset();
    else{
        wf.chapter=UINT_MAX;wf.current.first=-2;
        wcscpy(wf.status,L"Waiting for Storyteller");wf_display();
    }
}
static void wf_load(int timeline){
    if(timeline)swprintf(wf.key,96,L"Timeline-%ls",book.identity);
    else wcscpy(wf.key,L"Keywords");
    DWORD size=sizeof(wf.text);
    if(RegGetValueW(HKEY_CURRENT_USER,wf_key,wf.key,RRF_RT_REG_SZ,NULL,wf.text,&size)!=ERROR_SUCCESS ||
       !wf_parse(&wf.rules,wf.text,timeline)){
        wcscpy(wf.text,timeline?L"":world_defaults);
        wf_parse(&wf.rules,wf.text,timeline);
    }
}
static INT_PTR CALLBACK wf_editor(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    static int timeline;
    static WCHAR key[96];
    if(msg==WM_INITDIALOG){
        timeline=(int)lp;wcscpy(key,wf.key);
        theme_dialog(h);
        SetDlgItemTextW(h,6401,timeline?L"Timeline for this book. Enter one cue per line in ascending order, e.g. 00:01:30=Tavern,80. Times follow the source book.":
            L"One phrase per line, e.g. forest=Forest,90. Weights range from 1 to 100. At least one match must reach 70.");
        SendDlgItemMessageW(h,6402,EM_SETLIMITTEXT,WF_TEXT-1,0);
        SetDlgItemTextW(h,6402,wf.text);
        if(timeline)SetDlgItemTextW(h,6404,L"Clear");
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==6404){
        SetDlgItemTextW(h,6402,timeline?L"":world_defaults);return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK){
        WCHAR text[WF_TEXT];
        WorldRules candidate;
        GetDlgItemTextW(h,6402,text,WF_TEXT);
        if(!wf_parse(&candidate,text,timeline)){
            SetDlgItemTextW(h,6403,L"Check names, weights and line format. Use up to 128 rules.");return TRUE;
        }
        if(RegSetKeyValueW(HKEY_CURRENT_USER,wf_key,key,REG_SZ,text,(DWORD)((wcslen(text)+1)*sizeof(WCHAR)))!=ERROR_SUCCESS){
            SetDlgItemTextW(h,6403,L"Could not save your rules.");return TRUE;
        }
        EndDialog(h,IDOK);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    return FALSE;
}
static void wf_mode(int mode){
    if(mode==WF_TIME && (!book_thread || !book_ready)){
        SetDlgItemTextW(world_window,6360,L"Open a book in Storyteller first.");
        SendDlgItemMessageW(world_window,6301,CB_SETCURSEL,wf.mode,0);return;
    }
    if(wf.mode==WF_MANUAL)wf.manual=scene_player.mix.world;
    wf.mode=mode;wf.current.first=-2;wf.chapter=UINT_MAX;
    if(mode==WF_MANUAL){wf_manual(wf.manual);return;}
    if(mode==WF_GENRE){
        int id=(int)SendDlgItemMessageW(world_window,6304,CB_GETCURSEL,0,0);
        wf_apply((WorldMatch){id,-1,75,0});return;
    }
    wf_load(mode==WF_TIME);
    wf_set(wf.manual);
    wcscpy(wf.status,L"Waiting for Storyteller");
    wf_display();
}
static INT_PTR CALLBACK world_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        world_window=h;theme_dialog(h);
        const WCHAR *levels[]={L"Atmosphere only",L"Subtle immersion",L"Balanced immersion",L"Cinematic immersion",L"Custom"};
        for(int i=0;i<5;i++)SendDlgItemMessageW(h,6361,CB_ADDSTRING,0,(LPARAM)levels[i]);
        const WCHAR *modes[]={L"Manual",L"Smart Chapter",L"Custom Timeline",L"Genre preset"};
        for(int i=0;i<4;i++)SendDlgItemMessageW(h,6301,CB_ADDSTRING,0,(LPARAM)modes[i]);
        for(int i=0;i<WP_COUNT;i++)SendDlgItemMessageW(h,6304,CB_ADDSTRING,0,(LPARAM)world_names[i]);
        for(int i=1;i<W_SOUNDS;i++)SendDlgItemMessageW(h,6306,CB_ADDSTRING,0,(LPARAM)wf_sounds[i]);
        SendDlgItemMessageW(h,6312,CB_ADDSTRING,0,(LPARAM)L"Continuous");
        SendDlgItemMessageW(h,6312,CB_ADDSTRING,0,(LPARAM)L"Intermittent");
        SendDlgItemMessageW(h,6304,CB_SETCURSEL,0,0);
        SendDlgItemMessageW(h,6306,CB_SETCURSEL,0,0);
        for(int i=0;i<13;i++)SendDlgItemMessageW(h,6320+i,TBM_SETRANGE,FALSE,
            MAKELONG(i==W_PAN?-100:0,world_max(i<W_PARAMS?i:0)));
        wf_display();return TRUE;
    }
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=6320 && note->idFrom<=6332)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_HSCROLL && lp){
        int i=GetDlgCtrlID((HWND)lp)-6320;
        if(i<0 || i>=13 || (i<W_PARAMS && wf.slot<0))return FALSE;
        int n=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
        WorldMix m=scene_player.mix.world;world_enable(&m);
        if(i<W_PARAMS){
            m.layer[wf.slot].v[i]=n;
            if(wf.mode!=WF_MANUAL){wf_manual(m);return TRUE;}
        }else{
            if(i==9)m.atmos=n;
            if(i==10)m.effects=n;
            if(i==11)m.score=n;
            if(i==12)m.duck=n;
            wf.manual.enabled=1;wf.manual.atmos=m.atmos;wf.manual.effects=m.effects;
            wf.manual.score=m.score;wf.manual.duck=m.duck;
        }
        wf_levels_show(&m);wf_set(m);wf_put(i,n);return TRUE;
    }
    if(msg==WM_COMMAND){
        int id=LOWORD(wp);
        WorldMix m=scene_player.mix.world;
        if(id==6361 && HIWORD(wp)==CBN_SELCHANGE){
            int i=(int)SendDlgItemMessageW(h,6361,CB_GETCURSEL,0,0);
            if((unsigned)i<4){
                world_enable(&m);world_enable(&wf.manual);
                m.atmos=wf.manual.atmos=wf_levels[i][0];m.effects=wf.manual.effects=wf_levels[i][1];
                m.score=wf.manual.score=wf_levels[i][2];m.duck=wf.manual.duck=wf_levels[i][3];
                wf_set(m);wf_display();
            }
            return TRUE;
        }
        if(id==6301 && HIWORD(wp)==CBN_SELCHANGE){
            wf_mode((int)SendDlgItemMessageW(h,6301,CB_GETCURSEL,0,0));return TRUE;
        }
        if(id==6302){
            BOOL timeline=wf.mode==WF_TIME;
            wf_load(timeline);
            if(DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6400),h,wf_editor,timeline)==IDOK &&
               IsWindow(h) && (wf.mode==WF_TIME || wf.mode==WF_SMART))wf_mode(wf.mode);
            return TRUE;
        }
        if(id==6308 && HIWORD(wp)==LBN_SELCHANGE){
            int row=(int)SendDlgItemMessageW(h,6308,LB_GETCURSEL,0,0);
            wf.slot=(int)SendDlgItemMessageW(h,6308,LB_GETITEMDATA,row,0);
            wf_display();return TRUE;
        }
        if(id==6305 || (id==6304 && HIWORD(wp)==CBN_SELCHANGE && wf.mode==WF_GENRE)){
            if(wf.mode==WF_GENRE){wf_mode(WF_GENRE);return TRUE;}
            wf_begin();
            int profile=(int)SendDlgItemMessageW(h,6304,CB_GETCURSEL,0,0);
            memset(m.layer,0,sizeof(m.layer));world_profile(&m,profile,100);wf.slot=-1;
            wf_manual(m);return TRUE;
        }
        if(id==6311){
            SceneMix blank=at_anchor;
            blank.value[SC_MASTER]=scene_player.mix.value[SC_MASTER];
            blank.value[SC_OCEAN]=blank.value[SC_TONE]=blank.value[SC_NOISE]=0;
            scene_controls(scene_window,blank,TRUE);
            SetDlgItemTextW(scene_window,5702,L"");
            world_reset();return TRUE;
        }
        if(id==6307 || (id==6310 && wf.slot>=0)){
            int kind=(int)SendDlgItemMessageW(h,6306,CB_GETCURSEL,0,0)+1;
            int slot=world_add(&m,kind,55,0);
            if(slot>=0){
                wf_begin();
                if(id==6310)m.layer[slot]=m.layer[wf.slot];
                wf.slot=slot;wf_manual(m);
            }
            return TRUE;
        }
        if(id==6309 && wf.slot>=0){
            m.layer[wf.slot]=(WorldLayer){0};wf.slot=-1;wf_manual(m);return TRUE;
        }
        if(id==6312 && HIWORD(wp)==CBN_SELCHANGE && wf.slot>=0){
            m.layer[wf.slot].intermittent=(int)SendDlgItemMessageW(h,6312,CB_GETCURSEL,0,0);
            wf_manual(m);return TRUE;
        }
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_DESTROY)world_window=NULL;
    return FALSE;
}
static void world_open(HWND owner){
    HWND h=world_window;
    if(!h)h=CreateDialogParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(6300),owner,world_dialog,0);
    if(h){ShowWindow(h,SW_RESTORE);SetForegroundWindow(h);}
    else scene_status(owner,L"Could not open World Forge.");
}
