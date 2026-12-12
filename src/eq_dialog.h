/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
static const wchar_t preset_key[]=L"Software\\MANTRA\\Phase1\\EqualizerPresets";
static const struct {const wchar_t *name; EqSettings curve;} factory_eq[]={
    {L"Flat",{0,0,{0}}},
    {L"Bass lift",{0,-3,{3,3,2,1}}},
    {L"Vocal presence",{0,-3,{0,-1,-2,-1,1,2,3,1}}},
    {L"Soft treble",{0,0,{0,0,0,0,0,0,0,-1,-3,-4}}}
};
static BOOL read_eq(const wchar_t *key,const wchar_t *name,EqSettings *out){
    EqSettings candidate={0};DWORD bytes=sizeof(candidate);
    if(RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_BINARY,NULL,&candidate,&bytes)!=ERROR_SUCCESS ||
       bytes!=sizeof(candidate) || !eq_valid(&candidate))return FALSE;
    *out=candidate;return TRUE;
}
static void eq_publish(EqSettings s){
    AcquireSRWLockExclusive(&job.eq_lock);job.eq=s;ReleaseSRWLockExclusive(&job.eq_lock);
}
static void eq_controls(HWND h){
    CheckDlgButton(h,4901,job.eq.enabled?BST_CHECKED:BST_UNCHECKED);
    for(int i=0;i<=EQ_BANDS;i++){
        int gain=i?job.eq.band[i-1]:job.eq.preamp;
        SendDlgItemMessageW(h,4910+i,TBM_SETPOS,TRUE,gain);
        wchar_t value[16];swprintf(value,16,L"%+d dB",gain);SetDlgItemTextW(h,4930+i,value);
    }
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
        eq_controls(h);return TRUE;
    }
    EqSettings s=job.eq;
    if(msg==WM_HSCROLL && lp){
        int i=GetDlgCtrlID((HWND)lp)-4910;
        if(i<0 || i>EQ_BANDS)return FALSE;
        int gain=(int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
        if(i)s.band[i-1]=gain;else s.preamp=gain;
    }else if(msg==WM_COMMAND && LOWORD(wp)==4901)s.enabled=IsDlgButtonChecked(h,4901)==BST_CHECKED;
    else if(msg==WM_COMMAND && (LOWORD(wp)==4904 || (LOWORD(wp)==4902 && HIWORD(wp)==CBN_SELCHANGE))){
        int row=LOWORD(wp)==4904?0:(int)SendMessageW(combo,CB_GETCURSEL,0,0);
        if(row<0)return FALSE;
        EqSettings next={0};
        if((size_t)row<ARRAYSIZE(factory_eq))next=factory_eq[row].curve;
        else{
            wchar_t name[128];SendMessageW(combo,CB_GETLBTEXT,row,(LPARAM)name);
            if(!read_eq(preset_key,name,&next))return FALSE;
        }
        next.enabled=s.enabled;s=next;
        SendMessageW(combo,CB_SETCURSEL,row,0);
    }else if(msg==WM_COMMAND && LOWORD(wp)==4903){
        wchar_t name[128];GetWindowTextW(combo,name,ARRAYSIZE(name));
        if(!name[0]){MessageBoxW(h,L"Enter a preset name.",L"Equalizer",MB_OK);return TRUE;}
        int row=(int)SendMessageW(combo,CB_FINDSTRINGEXACT,-1,(LPARAM)name);
        if(row>=0 && (size_t)row<ARRAYSIZE(factory_eq)){
            MessageBoxW(h,L"Choose a new name for your custom preset.",L"Equalizer",MB_OK);return TRUE;
        }
        if(RegSetKeyValueW(HKEY_CURRENT_USER,preset_key,name,REG_BINARY,&s,sizeof(s))!=ERROR_SUCCESS)
            MessageBoxW(h,L"Could not save this preset.",L"Equalizer",MB_OK);
        else if(row==CB_ERR)SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name);
        return TRUE;
    }else if(msg==WM_CLOSE || (msg==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL))){
        if(RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"Equalizer",REG_BINARY,&s,sizeof(s))!=ERROR_SUCCESS)
            MessageBoxW(h,L"Could not save equalizer settings.",L"Equalizer",MB_OK);
        EndDialog(h,IDOK);return TRUE;
    }else return FALSE;
    eq_publish(s);eq_controls(h);return TRUE;
}
