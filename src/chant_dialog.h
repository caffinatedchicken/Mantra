/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
static HWND chant_window;
static const wchar_t *const chant_names[]={
    L"Off",L"Seven chakras",L"LAM",L"VAM",L"RAM",L"YAM",L"HAM",L"OM",L"AH"
};
static const wchar_t *const chant_sections[]={
    L"Root",L"Sacral",L"Solar plexus",L"Heart",L"Throat",L"Third eye",L"Crown"
};
static void chant_status(HWND h){
    const ChantOptions *c=&scene_player.mix.chant;
    int slot=(int)InterlockedCompareExchange(&scene_player.chant_slot,0,0);
    int total=chant_length(c),reps=chant_reps[c->repeats];
    int seconds=(c->value[CH_SECONDS]+2)*total;
    wchar_t text[150];
    if(!c->mode)wcscpy(text,L"Off  ·  Choose a mantra or Seven chakras to add this layer.");
    else if(!scene_thread)swprintf(text,150,L"One round  ·  %d:%02d  ·  Press Start in Soundscapes.",seconds/60,seconds%60);
    else if(slot>=total)wcscpy(text,L"Mantras complete  ·  Other layers continue.");
    else{
        int sound=chant_sound(c,slot);
        const wchar_t *section=c->mode==CH_ALL?chant_sections[slot/reps]:L"Single mantra";
        swprintf(text,150,L"%ls  ·  %ls  ·  %d / %d  ·  Round length %d:%02d",
            section,sound?chant_names[sound]:L"Pause",slot%reps+1,reps,seconds/60,seconds%60);
    }
    wchar_t current[150];
    GetDlgItemTextW(h,6040,current,150);
    if(wcscmp(text,current))SetDlgItemTextW(h,6040,text);
}
static void chant_display(const ChantOptions *c){
    HWND h=chant_window;
    if(!h)return;
    const int selection[]={c->mode,c->voice,c->repeats,c->crown};
    for(int i=0;i<4;i++)SendDlgItemMessageW(h,6001+i,CB_SETCURSEL,selection[i],0);
    EnableWindow(GetDlgItem(h,6004),c->mode==CH_ALL);
    CheckDlgButton(h,6005,c->bowls?BST_CHECKED:BST_UNCHECKED);
    CheckDlgButton(h,6006,c->loop?BST_CHECKED:BST_UNCHECKED);
    for(int i=0;i<CH_SLIDERS;i++){
        int v=c->value[i];
        SendDlgItemMessageW(h,6010+i,TBM_SETPOS,TRUE,v);
        wchar_t value[32];
        swprintf(value,32,i==CH_PITCH?L"%d Hz":i==CH_SECONDS?L"%d s":L"%d%%",v);
        SetDlgItemTextW(h,6030+i,value);
    }
    EnableWindow(GetDlgItem(h,6010+CH_TAIL),c->mode!=CH_AH);
    chant_status(h);
}
static void chant_choices(HWND h,int id,const wchar_t *const *items,int count){
    for(int i=0;i<count;i++)SendDlgItemMessageW(h,id,CB_ADDSTRING,0,(LPARAM)items[i]);
}
static INT_PTR CALLBACK chant_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        static const wchar_t *const voices[]={L"Deep",L"High (+1 octave)",L"Choir"};
        static const wchar_t *const endings[]={L"OM",L"AH",L"Pause"};
        chant_window=h;theme_dialog(h);
        chant_choices(h,6001,chant_names,ARRAYSIZE(chant_names));
        chant_choices(h,6002,voices,ARRAYSIZE(voices));
        chant_choices(h,6004,endings,ARRAYSIZE(endings));
        for(int i=0;i<(int)ARRAYSIZE(chant_reps);i++){
            wchar_t n[10];swprintf(n,10,L"%d",chant_reps[i]);
            SendDlgItemMessageW(h,6003,CB_ADDSTRING,0,(LPARAM)n);
        }
        for(int i=0;i<CH_SLIDERS;i++)
            SendDlgItemMessageW(h,6010+i,TBM_SETRANGE,FALSE,MAKELONG(chant_min[i],chant_max[i]));
        chant_display(&scene_player.mix.chant);
        SetTimer(h,1,200,NULL);
        return TRUE;
    }
    if(msg==WM_TIMER){chant_status(h);return TRUE;}
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=6010 && note->idFrom<6010+CH_SLIDERS)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){DestroyWindow(h);return TRUE;}
    if(msg==WM_DESTROY){KillTimer(h,1);chant_window=NULL;return TRUE;}
    SceneMix mix=scene_player.mix;
    ChantOptions *c=&mix.chant;
    int id=LOWORD(wp);
    if(msg==WM_HSCROLL && lp){
        int i=GetDlgCtrlID((HWND)lp)-6010;
        if(i<0 || i>=CH_SLIDERS)return FALSE;
        c->value[i]=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
    }else if(msg==WM_COMMAND && HIWORD(wp)==CBN_SELCHANGE && id>=6001 && id<=6004){
        int *fields[]={&c->mode,&c->voice,&c->repeats,&c->crown};
        *fields[id-6001]=(int)SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0);
    }else if(msg==WM_COMMAND && HIWORD(wp)==BN_CLICKED && (id==6005 || id==6006)){
        int checked=IsDlgButtonChecked(h,id)==BST_CHECKED;
        if(id==6005)c->bowls=checked;else c->loop=checked;
    }else return FALSE;
    if(scene_valid(&mix))scene_controls(scene_window,mix,FALSE);
    return TRUE;
}
