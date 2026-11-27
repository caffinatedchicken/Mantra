// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/visual_feed.h"
#include <assert.h>
#include <string.h>
int main(void){
    VisualFeed f={0};const uint8_t pcm[]={0,0,0x80,0xff,0xff,0x7f,0,0,0,0,0,0};
    feed_pcm(&f,pcm,2,2,3,44100);
    assert(f.head==2 && f.stereo[0]==0 && f.stereo[1]==255 && f.stereo[2]==128 && f.stereo[3]==128);
    uint8_t mono[960]={0};f=(VisualFeed){0};feed_pcm(&f,mono,480,1,2,96000);
    assert(f.head==220 && f.stereo[0]==128 && f.stereo[1]==128);
}
