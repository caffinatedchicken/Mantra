// SPDX-License-Identifier: GPL-3.0-or-later
#include "ambient_spectrum.h"
extern void ambient_capture(BOOL enable);
extern BOOL ambient_snapshot(BYTE *out,unsigned *seen);
static DWORD ambient_mode=1;
static HMENU ambient_menu;
static float ambient_bars[AMBIENT_BANDS],ambient_targets[AMBIENT_BANDS];
static BOOL ambient_running,ambient_capturing;
enum { AMBIENT_TIMER=5 };

static RECT ambient_area(RECT face){
    if(face.bottom<70)return (RECT){118,2,face.right-118,face.bottom-2};
    return (RECT){64,28,face.right-17,face.bottom-6};
}

static void ambient_tick(void){
    static unsigned seen;
    static ULONGLONG updated;
    BOOL visible=ambient_mode && !IsIconic(win) && IsWindowVisible(front_plate);
    BOOL playing=visible && thread && !InterlockedCompareExchange(&job.paused,0,0) &&
                 WaitForSingleObject(thread,0)==WAIT_TIMEOUT;
    if(playing!=ambient_capturing){
        ambient_capture(playing);
        ambient_capturing=playing;
        updated=0;
    }
    if(!ambient_running && !playing)return;
    if(!ambient_running)ambient_running=SetTimer(win,AMBIENT_TIMER,33,NULL)!=0;
    BYTE samples[2*AMBIENT_FRAMES];
    ULONGLONG now=GetTickCount64();
    if(playing && ambient_snapshot(samples,&seen)){
        ambient_analyze(samples,ambient_targets);
        updated=now;
    }
    int changed=ambient_step(ambient_bars,playing && updated && now-updated<180?ambient_targets:NULL);
    if(!visible){memset(ambient_bars,0,sizeof(ambient_bars));}
    if(changed || !visible){
        RECT face;GetClientRect(front_plate,&face);
        RECT area=ambient_area(face);InvalidateRect(front_plate,&area,FALSE);
    }
    if(!playing && (!changed || !visible)){
        KillTimer(win,AMBIENT_TIMER);ambient_running=FALSE;
    }
}

static void paint_ambient(HDC dc,RECT face,COLORREF base,COLORREF accent){
    static const float opacity[]={0,0.20f,0.28f,0.38f};
    RECT area=ambient_area(face);
    int width=area.right-area.left,height=area.bottom-area.top;
    if(!ambient_mode || width<AMBIENT_BANDS || height<1 || !RectVisible(dc,&area))return;
    for(int i=0;i<AMBIENT_BANDS;i++){
        int pixels=(int)(ambient_bars[i]*height+0.5f);
        if(!pixels)continue;
        float edge=fminf(1.0f,fminf(i+0.5f,AMBIENT_BANDS-i-0.5f)/4.0f);
        int left=area.left+i*width/AMBIENT_BANDS;
        int right=area.left+(i+1)*width/AMBIENT_BANDS;
        int gap=max(1,(right-left)/8);
        for(int slice=0;slice<6;slice++){
            float alpha=opacity[ambient_mode]*edge*(1.0f-0.11f*slice);
            int r=GetRValue(base)+(int)((GetRValue(accent)-GetRValue(base))*alpha);
            int g=GetGValue(base)+(int)((GetGValue(accent)-GetGValue(base))*alpha);
            int b=GetBValue(base)+(int)((GetBValue(accent)-GetBValue(base))*alpha);
            RECT bar={left+gap/2,area.bottom-(slice+1)*pixels/6,right-(gap+1)/2,area.bottom-slice*pixels/6};
            if(bar.bottom>bar.top)face_rect(dc,bar,RGB(r,g,b));
        }
    }
}
