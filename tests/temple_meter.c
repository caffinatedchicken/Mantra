// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/temple_meter.h"
#include <assert.h>
#include <stdio.h>
static void tone(uint8_t *pcm,float left,float right,unsigned rate){
    for(int i=0;i<TEMPLE_SAMPLES;i++){
        pcm[2*i]=(uint8_t)(128+100*sinf(6.28318530718f*left*i/rate));
        pcm[2*i+1]=(uint8_t)(128+100*sinf(6.28318530718f*right*i/rate));
    }
}
int main(void){
    uint8_t pcm[TEMPLE_SAMPLES*2];memset(pcm,128,sizeof(pcm));
    TempleLevels quiet=temple_analyse(pcm,44100);
    for(int i=0;i<2;i++)assert(quiet.rms[i]==0&&quiet.bass[i]==0&&quiet.peak[i]==0);
    tone(pcm,65,1500,44100);
    TempleLevels signal=temple_analyse(pcm,44100);
    assert(signal.rms[0]>.4f&&signal.rms[1]>.4f&&fabsf(signal.rms[0]-signal.rms[1])<.15f);
    assert(signal.bass[0]>signal.bass[1]*4);
    // Muting one channel in the fixture does not affect the other meter.
    for(int i=0;i<TEMPLE_SAMPLES;i++)pcm[2*i+1]=128;
    TempleLevels left=temple_analyse(pcm,44100);
    assert(left.rms[0]==signal.rms[0]&&left.peak[0]==signal.peak[0]&&left.bass[0]==signal.bass[0]);
    assert(left.rms[1]==0&&left.bass[1]==0&&left.peak[1]==0);
    assert(temple_analyse(pcm,0).rms[0]==0&&temple_analyse(pcm,96000).rms[0]==0);
    assert(temple_db(0)==-40&&fabsf(temple_db(.1f)+20)<.001f&&temple_needle(1)==1);
    assert(temple_needle(.25f)>temple_needle(.1f));
    TempleLevels shown=quiet;
    for(int i=0;i<40;i++)temple_smooth(&shown,&left,.033f);
    assert(fabsf(shown.rms[0]-left.rms[0])<.001f&&shown.rms[1]==0);
    for(int i=0;i<150;i++)temple_smooth(&shown,&quiet,.033f);
    assert(shown.rms[0]==0&&shown.bass[0]==0&&shown.peak[0]==0);
    assert(temple_envelope(.5f,1,-1,.1f,.3f)==.5f);
    assert(temple_needle(NAN)==0);
    // Presentation is bounded, and the retained main menu never shifts the
    // drawing/hit geometry. Fullscreen covers the parent's complete client.
    assert(temple_menu_height(0)==35&&temple_menu_height(1)==0);
    assert(temple_surface_ok(1280,720)&&temple_surface_ok(3840,2160));
    assert(!temple_surface_ok(0,720)&&!temple_surface_ok(8192,8192)&&!temple_surface_ok(UINT32_MAX,720));
    // Same geometry drives drawing and mouse actions at any aspect ratio.
    TempleViewport p=temple_viewport(1920,1080);assert(p.scale==1.5f&&p.x==0&&p.y==0);
    p=temple_viewport(1200,900);assert(p.y>100&&p.x==0);
    float x,y;
    assert(!temple_coords(p,100,10,&x,&y));
    for(int i=TEMPLE_LEFT;i<=TEMPLE_CLOSE;i++){
        TempleRect r=temple_rect((enum TempleHit)i);
        assert(temple_coords(p,p.x+(r.x+r.w/2)*p.scale,p.y+(r.y+r.h/2)*p.scale,&x,&y));
        assert(temple_hit(x,y)==(enum TempleHit)i);
    }
    assert(temple_hit(640,350)==TEMPLE_NONE);
    TempleRect seek=temple_rect(TEMPLE_SEEK);
    assert(temple_seek(seek.x)==0&&temple_seek(seek.x+seek.w/2)==5000&&temple_seek(seek.x+seek.w+50)==10000);
    assert(temple_volume_drag(50,-100)==100&&temple_volume_drag(50,100)==0&&temple_volume_drag(50,0)==50);
    puts("PASS Golden Temple stereo RMS/peaks, independent bass, silence decay, letterbox hit tests and volume/seek bounds");
}
