/* SPDX-License-Identifier: GPL-3.0-or-later */
static void layout_panels(void);
#include "floating.h"
#include "compact_display.h"
static int split1=320,split2=660,split_drag;
static int clamp_panel(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static void layout_panels(void) {
    RECT r;GetClientRect(win,&r);
    int width=r.right,extra=r.bottom-625;
    int visible_status=readout_height(floats[0] && floats[1],detail_status,status_height,r.bottom-30);
    int face_height=floats[0] && floats[1] && r.bottom<270?46:108;
    if(face_height==46)visible_status=detail_status?0:min(status_height,r.bottom-190);
    int reclaimed=99-visible_status;
    if(!playlist || width<600)return;
    if(signal)ShowWindow(signal,visible_status?SW_SHOWNA:SW_HIDE);
    int a=clamp_panel(split1*width/1000,140,width-320);
    int b=clamp_panel(split2*width/1000,a+145,width-155);
    for(int i=0;i<anchors_count;i++){
        Anchor c=anchors[i];
        if(GetParent(c.h)!=win)continue;
        if(c.h==front_plate){
            MoveWindow(c.h,14,35,width-28,face_height,TRUE);

        }else if(c.h==signal){
            MoveWindow(c.h,22,38+face_height,width-44,max(1,visible_status),TRUE);
        }else if(c.y==105){
            MoveWindow(c.h,c.x,250-reclaimed,c.width,c.height,TRUE);
        }else if(c.h==nav_search_box || c.h==albums || c.h==tracks || c.h==playlist || c.y==157){
            int start=c.x==20?20:c.x==355?a+5:b+5;
            int end=c.x==20?a-5:c.x==355?b-5:width-20;
            if(floats[LIBRARY_PANEL]){start=20;end=width-20;}
            if(floats[QUEUE_PANEL] && c.x==355)end=width-20;
            MoveWindow(c.h,start,c.y+137-reclaimed,end-start,c.height+((c.h==albums || c.h==tracks || c.h==playlist)?extra+reclaimed-30:0),TRUE);
        }else if(c.y>=328){
            int w=c.width,x=c.x;
            if(c.y==399 && c.h!=retry_button){
                int order[]={PREVIOUS,PLAY,STOP,NEXT,SHUFFLE,REPEAT,ROULETTE};
                int slot=0;while(slot<7 && GetDlgCtrlID(c.h)!=order[slot])++slot;
                w=54;x=(width-7*60+6)/2+slot*60;
            }
            if(c.h==retry_button){x=width-158;w=148;}

            if(c.h==time_label)x+=width-705;
            if(c.h==album_info || c.h==seek_bar)w+=width-705;
            int y=c.y+extra+107;
            if(c.y==399)y=r.bottom-59;
            if(c.h==volume_bar)y=r.bottom-43;
            if(c.h==volume_label)y=r.bottom-63;
            if(c.h==seek_bar || c.h==time_label)y=r.bottom-105+(c.y-354);
            if(c.y==399 && c.h!=retry_button){
                /* A sibling may still occupy the destination during layout.
                   Repaint the icon at its final position after all moves. */
                SetWindowPos(c.h,NULL,x,y,w,c.height,
                    SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
                InvalidateRect(c.h,NULL,FALSE);
            }else MoveWindow(c.h,x,y,w,c.height,TRUE);
        }
    }
}
static int divider_at(int x,int y){
    RECT r;GetClientRect(win,&r);
    if(floats[LIBRARY_PANEL] || y<157 || y>r.bottom-301)return 0;
    if(abs(x-clamp_panel(split1*r.right/1000,140,r.right-320))<=5)return 1;
    if(floats[QUEUE_PANEL])return 0;
    RECT track;GetWindowRect(tracks,&track);
    POINT pt={track.right,0};ScreenToClient(win,&pt);
    return abs(x-pt.x-5)<=5?2:0;
}
