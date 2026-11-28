/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Outer window rectangles in the selected monitor's work area. */
static int starter_rects(RECT work,int min_w,int main_h,RECT *main,RECT panels[2]){
    int width=work.right-work.left,height=work.bottom-work.top;
    int side=width>=min_w+490 && height>=460;
    if(width<min_w || height<(side?(main_h>460?main_h:460):main_h+230))return 0;
    int mw=side?min(width-490,1000):min(width,1060);
    int pw=side?min(640,width-mw):mw;
    int ph=side?min(340,height/2):min(365,height-main_h);
    int total_w=side?mw+pw:mw,total_h=side?max(main_h,2*ph):main_h+ph;
    int x=work.left+(width-total_w)/2,y=work.top+(height-total_h)/2;
    *main=(RECT){x,y,x+mw,y+main_h};
    if(side){
        panels[0]=(RECT){x+mw,y,x+total_w,y+ph};
        panels[1]=(RECT){x+mw,y+ph,x+total_w,y+2*ph};
    }else{
        int split=mw*60/100;
        panels[0]=(RECT){x,y+main_h,x+split,y+total_h};
        panels[1]=(RECT){x+split,y+main_h,x+mw,y+total_h};
    }
    return 1;
}
