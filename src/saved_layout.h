/* SPDX-License-Identifier: GPL-3.0-or-later */
typedef struct {
    DWORD version,detached;
    int split[2],parent[2];
    POINT offset[2];
    WINDOWPLACEMENT placement[3];
} SavedLayout;
static void save_layout(void){
    SavedLayout s={0};s.version=1;s.split[0]=split1;s.split[1]=split2;
    for(int i=0;i<=MAIN_PANEL;i++){
        HWND h=panel_window(i);if(!h)continue;
        s.placement[i].length=sizeof(WINDOWPLACEMENT);GetWindowPlacement(h,&s.placement[i]);
        if(i<MAIN_PANEL){s.detached|=1u<<i;s.parent[i]=attached_to[i];s.offset[i]=relative_pos[i];}
    }
    RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"Layout",REG_BINARY,&s,sizeof(s));
}
static void restore_layout(void){
    SavedLayout s;DWORD bytes=sizeof(s);
    if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"Layout",RRF_RT_REG_BINARY,NULL,&s,&bytes)!=ERROR_SUCCESS ||
       bytes!=sizeof(s) || s.version!=1 || s.detached>3){arrange_listening_windows();return;}
    if(s.split[0]>0 && s.split[0]<s.split[1] && s.split[1]<1000){split1=s.split[0];split2=s.split[1];}
    for(int i=0;i<PANEL_COUNT;i++)if(s.detached&(1u<<i))toggle_float(i);
    for(int i=MAIN_PANEL;i>=0;i--){
        HWND h=panel_window(i);WINDOWPLACEMENT p=s.placement[i];
        if(!h || p.length!=sizeof(p) || IsRectEmpty(&p.rcNormalPosition))continue;
        if(!MonitorFromRect(&p.rcNormalPosition,MONITOR_DEFAULTTONULL))continue;
        if(p.showCmd!=SW_SHOWMAXIMIZED)p.showCmd=SW_SHOWNORMAL;
        SetWindowPlacement(h,&p);
    }
    for(int i=0;i<PANEL_COUNT;i++){
        int parent=s.parent[i];
        if(!floats[i] || parent<0 || parent>MAIN_PANEL || parent==i || !panel_window(parent))continue;
        if(parent!=MAIN_PANEL && s.parent[parent]==i)continue;
        RECT r;GetWindowRect(floats[i],&r);
        RECT anchor;GetWindowRect(panel_window(parent),&anchor);
        if(abs(r.left-anchor.left-s.offset[i].x)>16 || abs(r.top-anchor.top-s.offset[i].y)>16)continue;
        attached_to[i]=parent;relative_pos[i]=s.offset[i];
    }
    layout_panels();
}
