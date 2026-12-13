/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
static const wchar_t preset_key[]=L"Software\\MANTRA\\Phase1\\EqualizerPresets";
#include "eq_presets.h"
static BOOL read_eq(const wchar_t *key,const wchar_t *name,EqSettings *out){
    EqSettings candidate={0};DWORD bytes=sizeof(candidate);
    if(RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_BINARY,NULL,&candidate,&bytes)!=ERROR_SUCCESS ||
       bytes!=sizeof(candidate) || !eq_valid(&candidate))return FALSE;
    *out=candidate;return TRUE;
}
static void eq_publish(EqSettings s){
    AcquireSRWLockExclusive(&job.eq_lock);job.eq=s;ReleaseSRWLockExclusive(&job.eq_lock);
}
#include "eq_view.h"
#include "eq_files.h"
static int eq_origin;
static LONG eq_graph_rate;
static void eq_controls(HWND h){
    CheckDlgButton(h,4901,job.eq.enabled?BST_CHECKED:BST_UNCHECKED);
    SetDlgItemTextW(h,4950,job.eq.enabled?L"A/B: processed":L"A/B: bypass");
    BOOL custom=eq_origin>=(int)ARRAYSIZE(factory_eq);
    EnableWindow(GetDlgItem(h,4952),custom);EnableWindow(GetDlgItem(h,4953),custom);
    BOOL modified=eq_origin>=0 && !custom &&
        (factory_eq[eq_origin].curve.preamp!=job.eq.preamp ||
         memcmp(factory_eq[eq_origin].curve.band,job.eq.band,sizeof(job.eq.band)));
    SetDlgItemTextW(h,4951,modified?L"Modified factory preset":L"Stereo peak protection");
    for(int i=0;i<=EQ_BANDS;i++){
        int gain=i?job.eq.band[i-1]:job.eq.preamp;
        SendDlgItemMessageW(h,4910+i,TBM_SETPOS,TRUE,i?-gain:gain);
        wchar_t value[16];swprintf(value,16,L"%+d dB",gain);SetDlgItemTextW(h,4930+i,value);
    }
    InvalidateRect(GetDlgItem(h,4960),NULL,FALSE);
}
static BOOL eq_store(HWND h,HWND combo,const wchar_t *name,const EqSettings *curve,BOOL replace){
    int row=(int)SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)name);
    if(!name[0] || (row>=0 && (row<(int)ARRAYSIZE(factory_eq) || !replace))){
        MessageBoxW(h,L"Enter a new custom name in the preset field.",L"Equalizer",MB_OK);return FALSE;
    }
    if(row>=0 && MessageBoxW(h,L"Replace the saved preset?",L"Equalizer",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return FALSE;
    if(RegSetKeyValueW(HKEY_CURRENT_USER,preset_key,name,REG_BINARY,curve,sizeof(*curve))!=ERROR_SUCCESS){
        MessageBoxW(h,L"Could not save this preset.",L"Equalizer",MB_OK);return FALSE;
    }
    if(row<0)row=(int)SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name);
    eq_origin=row;SendMessageW(combo,CB_SETCURSEL,row,0);return TRUE;
}
static INT_PTR CALLBACK eq_dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    HWND combo=GetDlgItem(h,4902);
    if(msg==WM_INITDIALOG){
        for(size_t i=0;i<ARRAYSIZE(factory_eq);i++)SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)factory_eq[i].name);
        HKEY key;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,preset_key,0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS){
            for(DWORD i=0;;i++){
                wchar_t name[128];DWORD size=ARRAYSIZE(name);
                LONG result=RegEnumValueW(key,i,name,&size,NULL,NULL,NULL,NULL);
                if(result==ERROR_MORE_DATA)continue;
                if(result!=ERROR_SUCCESS)break;
                SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name);
            }
            RegCloseKey(key);
        }
        SendMessageW(combo,CB_LIMITTEXT,100,0);
        for(int i=0;i<=EQ_BANDS;i++)SendDlgItemMessageW(h,4910+i,TBM_SETRANGE,FALSE,MAKELONG(-12,12));
        wchar_t last[128]=L"";DWORD bytes=sizeof(last);
        eq_origin=CB_ERR;
        if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"EqualizerPreset",RRF_RT_REG_SZ,NULL,last,&bytes)==ERROR_SUCCESS)
            eq_origin=(int)SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)last);
        if(eq_origin==CB_ERR && !job.eq.preamp && !memcmp(job.eq.band,factory_eq[0].curve.band,sizeof(job.eq.band)))eq_origin=0;
        SendMessageW(combo,CB_SETCURSEL,eq_origin,0);
        for(int i=0;i<=EQ_BANDS;i++)SetWindowSubclass(GetDlgItem(h,4910+i),eq_slider,1,0);
        theme_dialog(h);eq_layout(h);eq_graph_rate=InterlockedCompareExchange(&job.eq_rate,0,0);
        SetTimer(h,1,500,NULL);
        eq_controls(h);return TRUE;
    }
    if(msg==WM_SIZE){eq_layout(h);return TRUE;}
    if(msg==WM_GETMINMAXINFO){
        RECT r={0,0,330,215};MapDialogRect(h,&r);
        AdjustWindowRectEx(&r,(DWORD)GetWindowLongPtrW(h,GWL_STYLE),FALSE,(DWORD)GetWindowLongPtrW(h,GWL_EXSTYLE));
        ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){r.right-r.left,r.bottom-r.top};return TRUE;
    }
    if(msg==WM_TIMER && wp==1){
        LONG rate=InterlockedCompareExchange(&job.eq_rate,0,0);
        if(rate!=eq_graph_rate){eq_graph_rate=rate;InvalidateRect(GetDlgItem(h,4960),NULL,FALSE);}
        return TRUE;
    }
    if(msg==WM_DRAWITEM && wp==4902){eq_draw_preset((DRAWITEMSTRUCT*)lp);return TRUE;}
    if(msg==WM_DRAWITEM && wp==4960){eq_plot((DRAWITEMSTRUCT*)lp,eq_graph_rate>0?(unsigned)eq_graph_rate:48000);return TRUE;}
    if(msg==WM_NOTIFY){
        NMHDR *note=(NMHDR*)lp;
        if(note->code==NM_CUSTOMDRAW && note->idFrom>=4910 && note->idFrom<=4920)
            return eq_draw_slider(h,(NMCUSTOMDRAW*)lp);
    }
    EqSettings s=job.eq;
    if((msg==WM_HSCROLL || msg==WM_VSCROLL) && lp){
        int i=GetDlgCtrlID((HWND)lp)-4910;
        if(i<0 || i>EQ_BANDS)return FALSE;
        int gain=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
        if(i)s.band[i-1]=-gain;else s.preamp=gain;
    }else if(msg==WM_COMMAND && LOWORD(wp)==4901)s.enabled=IsDlgButtonChecked(h,4901)==BST_CHECKED;
    else if(msg==WM_COMMAND && LOWORD(wp)==4950)s.enabled=!s.enabled;
    else if(msg==WM_COMMAND && (LOWORD(wp)==4904 || (LOWORD(wp)==4902 && HIWORD(wp)==CBN_SELCHANGE))){
        int row=LOWORD(wp)==4904?0:(int)SendMessageW(combo,CB_GETCURSEL,0,0);
        if(row<0)return FALSE;
        EqSettings next={0};
        if((size_t)row<ARRAYSIZE(factory_eq))next=factory_eq[row].curve;
        else{
            wchar_t name[128];SendMessageW(combo,CB_GETLBTEXT,row,(LPARAM)name);
            if(!read_eq(preset_key,name,&next))return FALSE;
        }
        next.enabled=s.enabled;s=next;eq_origin=row;
        SendMessageW(combo,CB_SETCURSEL,row,0);
    }else if(msg==WM_COMMAND && LOWORD(wp)==4903){
        wchar_t name[128];GetWindowTextW(combo,name,ARRAYSIZE(name));
        if(!eq_store(h,combo,name,&s,TRUE))return TRUE;
    }else if(msg==WM_COMMAND && (LOWORD(wp)==4952 || LOWORD(wp)==4953)){
        if(eq_origin<(int)ARRAYSIZE(factory_eq))return TRUE;
        int old=eq_origin;wchar_t before[128],after[128];
        SendMessageW(combo,CB_GETLBTEXT,old,(LPARAM)before);
        if(LOWORD(wp)==4952){
            GetWindowTextW(combo,after,ARRAYSIZE(after));
            EqSettings saved;
            if(!read_eq(preset_key,before,&saved) || !eq_store(h,combo,after,&saved,FALSE))return TRUE;
        }else if(MessageBoxW(h,L"Delete this custom preset?",before,MB_YESNO|MB_DEFBUTTON2)!=IDYES)return TRUE;
        if(RegDeleteKeyValueW(HKEY_CURRENT_USER,preset_key,before)==ERROR_SUCCESS){
            SendMessageW(combo,CB_DELETESTRING,old,0);
            eq_origin=LOWORD(wp)==4952?(int)SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)after):CB_ERR;
            SendMessageW(combo,CB_SETCURSEL,eq_origin,0);
        }else MessageBoxW(h,L"Could not remove the old preset.",L"Equalizer",MB_OK);
    }else if(msg==WM_COMMAND && (LOWORD(wp)==4954 || LOWORD(wp)==4955)){
        BOOL writing=LOWORD(wp)==4955;wchar_t name[128]=L"";
        if(!eq_file(h,writing,&s,name) || writing)return TRUE;
        if(!eq_store(h,combo,name,&s,TRUE)){
            SetWindowTextW(combo,name);eq_origin=CB_ERR;
        }
    }else if(msg==WM_CLOSE || (msg==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL))){
        wchar_t name[128]=L"";
        if(eq_origin>=0)SendMessageW(combo,CB_GETLBTEXT,eq_origin,(LPARAM)name);
        RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"EqualizerPreset",REG_SZ,name,(DWORD)(wcslen(name)+1)*sizeof(*name));
        if(RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"Equalizer",REG_BINARY,&s,sizeof(s))!=ERROR_SUCCESS)
            MessageBoxW(h,L"Could not save equalizer settings.",L"Equalizer",MB_OK);
        EndDialog(h,IDOK);return TRUE;
    }else return FALSE;
    eq_publish(s);eq_controls(h);return TRUE;
}
