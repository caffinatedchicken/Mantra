// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/skin_palette.h"
#include <assert.h>
#include <math.h>

static double linear(unsigned c){
    double v=c/255.0;
    return v<=0.04045?v/12.92:pow((v+0.055)/1.055,2.4);
}
static double luminance(unsigned c){
    return .2126*linear(c&255)+.7152*linear((c>>8)&255)+.0722*linear(c>>16);
}
int main(void){
    const unsigned ink=244|(225<<8)|(202<<16);
    for(unsigned h=0;h<360;h++){
        for(unsigned lock=0;lock<8;lock++){
            SkinPalette p={360,360,360};skin_roll(&p,lock,h);assert(skin_valid(p));
            assert((p.bg==360)==!!(lock&LOCK_BG));
            assert((p.display==360)==!!(lock&LOCK_DISPLAY));
            assert((p.button==360)==!!(lock&LOCK_BUTTON));
        }
        unsigned surfaces[]={skin_color(h,20,37,0),skin_color(h,34,60,0),
                             skin_color(h,54,94,0),skin_color(h,62,104,0),
                             skin_color(h,56,95,0),skin_color(h,42,72,0)};
        for(unsigned i=0;i<sizeof(surfaces)/sizeof(*surfaces);i++)
            assert((luminance(ink)+.05)/(luminance(surfaces[i])+.05)>=4.5);
    }
    assert(!skin_valid((SkinPalette){361,0,0}));
}
