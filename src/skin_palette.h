// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
enum { SKIN_ORIGINAL=360, LOCK_BG=1, LOCK_DISPLAY=2, LOCK_BUTTON=4, ROLL_START=8, ROLL_ALBUM=16 };
typedef struct { unsigned bg,display,button; } SkinPalette;

/* Hue sets the proportions; fixed channel bounds keep dark surfaces and light ink legible. */
static unsigned skin_channel(unsigned hue,int low,int high){
    int wave=hue<60?60:hue<120?120-(int)hue:hue<240?0:hue<300?(int)hue-240:60;
    return low+(high-low)*wave/60;
}
static uint32_t skin_color(unsigned hue,int low,int high,uint32_t original){
    if(hue==SKIN_ORIGINAL)return original;
    return skin_channel(hue,low,high) | skin_channel((hue+240)%360,low,high)<<8 |
           skin_channel((hue+120)%360,low,high)<<16;
}
static void skin_roll(SkinPalette *p,unsigned flags,unsigned hue){
    if(!(flags&LOCK_BG))p->bg=hue;
    if(!(flags&LOCK_DISPLAY))p->display=(hue+28)%360;
    if(!(flags&LOCK_BUTTON))p->button=(hue+332)%360;
}
static int skin_valid(SkinPalette p){
    return p.bg<=SKIN_ORIGINAL && p.display<=SKIN_ORIGINAL && p.button<=SKIN_ORIGINAL;
}
