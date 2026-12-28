// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/temple_meter.h"
#include "../src/temple_skins.h"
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
    // Normal listening levels now produce visible but bounded movement and
    // illumination. The source RMS/dBFS meter itself is unchanged.
    assert(temple_driver_motion(0,1)==0&&temple_driver_motion(1.f/128,1)==0);
    assert(temple_driver_motion(.04f,1)>3.5f&&temple_driver_motion(.12f,1)>temple_driver_motion(.04f,1)+2);
    assert(temple_driver_motion(1,1)<11&&temple_driver_motion(1,0)<4);
    assert(temple_peak_light(0)==0&&temple_peak_light(.1f)>.4f&&temple_peak_light(.2f)>temple_peak_light(.1f));
    assert(temple_tube_glow(0)==0&&temple_tube_glow(.1f)>20&&temple_tube_glow(1)<53);
    // Quiet stereo fixture, not a fully amplified synthetic demonstration.
    memset(pcm,128,sizeof(pcm));
    for(int i=0;i<TEMPLE_SAMPLES;i++)pcm[2*i]=(uint8_t)(128+9*sinf(6.28318530718f*65*i/44100));
    TempleLevels quiet_bass=temple_analyse(pcm,44100);
    assert(temple_driver_motion(quiet_bass.bass[0],1)>3);
    assert(temple_driver_motion(quiet_bass.bass[1],1)==0);
    assert(temple_peak_light(quiet_bass.peak[0])>0&&temple_peak_light(quiet_bass.peak[1])==0);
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
    for(int i=TEMPLE_LEFT;i<=TEMPLE_SKIN_NEXT;i++){
        TempleRect r=temple_rect((enum TempleHit)i);
        assert(temple_coords(p,p.x+(r.x+r.w/2)*p.scale,p.y+(r.y+r.h/2)*p.scale,&x,&y));
        assert(temple_hit(x,y)==(enum TempleHit)i);
    }
    assert(temple_hit(640,350)==TEMPLE_NONE);
    // Header action and ultrawide card use the same coordinates for drawing
    // and hit-testing. The blank margin and hidden header cannot trigger it.
    TempleRect button=temple_roulette_rect(p);
    assert(!temple_roulette_side(p)&&button.x<1280);
    assert(temple_hit_view(p,p.x+(button.x+button.w/2)*p.scale,p.y+(button.y+button.h/2)*p.scale,&x,&y)==TEMPLE_ROULETTE);
    p=temple_viewport(3440,1440);
    assert(temple_roulette_side(p));
    TempleRect card=temple_roulette_rect(p);
    assert(card.x>1280&&p.x+(card.x+card.w)*p.scale<3440);
    assert(temple_hit_view(p,p.x+(card.x+card.w/2)*p.scale,p.y+(card.y+card.h/2)*p.scale,&x,&y)==TEMPLE_ROULETTE);
    assert(temple_hit_view(p,p.x+(button.x+button.w/2)*p.scale,p.y+(button.y+button.h/2)*p.scale,&x,&y)==TEMPLE_NONE);
    assert(temple_hit_view(p,10,10,&x,&y)==TEMPLE_NONE);

    TempleRect seek=temple_rect(TEMPLE_SEEK);
    assert(temple_seek(seek.x)==0&&temple_seek(seek.x+seek.w/2)==5000&&temple_seek(seek.x+seek.w+50)==10000);
    assert(temple_volume_drag(50,-100)==100&&temple_volume_drag(50,100)==0&&temple_volume_drag(50,0)==50);
    // Every bundled skin has its own resource and tint. The original theme
    // and grayscale colors remain unchanged; invalid saved IDs use Gold.
    assert(TEMPLE_SKIN_COUNT==4&&!temple_skin_valid(UINT32_MAX));
    assert(temple_skin(UINT32_MAX)==temple_skin(TEMPLE_SKIN_GOLD));
    assert(temple_skin_next(UINT32_MAX)==TEMPLE_SKIN_GOLD);
    for(unsigned i=0;i<TEMPLE_SKIN_COUNT;i++){
        const TempleSkin *skin=temple_skin(i);
        assert(skin->resource==2403+i&&skin->name[0]&&skin->subtitle[0]);
        assert(temple_skin_next(i)==(i+1)%TEMPLE_SKIN_COUNT);
        assert(temple_skin_tint(i,0x808080)==0x808080);
        assert(temple_skin_tint(i,0x000000)==0&&temple_skin_tint(i,0xffffff)==0xffffff);
        for(unsigned j=0;j<i;j++){
            assert(skin->resource!=temple_skin(j)->resource);
            assert(temple_skin_tint(i,0xe6b35d)!=temple_skin_tint(j,0xe6b35d));
            assert(temple_skin_tint(i,0xb16aed)!=temple_skin_tint(j,0xb16aed));
        }
        for(unsigned ch=0;ch<2;ch++){
            assert(skin->valve_x[ch]-skin->rx>=0&&skin->valve_x[ch]+skin->rx<=TEMPLE_W);
            assert(skin->valve_y-skin->ry>=0&&skin->valve_y+skin->ry<=TEMPLE_H);
        }
    }
    assert(temple_skin_tint(TEMPLE_SKIN_GOLD,0xe6b35d)==0xe6b35d);
    assert(temple_skin_tint(TEMPLE_SKIN_GOLD,0xb16aed)==0xb16aed);
    assert(temple_skin_tint(UINT32_MAX,0xe6b35d)==0xe6b35d);
    puts("PASS four UI Beaking resources, palette tints, stable original and skin cycling");
    puts("PASS Golden Temple stereo RMS/peaks, independent bass, silence decay, letterbox hit tests and volume/seek bounds");
}
