// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

// The visual feed contains 1024 interleaved unsigned 8-bit source samples.
// This is visual metering only: no reads of the playback buffer, no DSP writes.
enum { TEMPLE_W=1280, TEMPLE_H=720, TEMPLE_SAMPLES=1024, TEMPLE_MENU_HEIGHT=35 };
typedef struct { float rms[2],peak[2],bass[2]; } TempleLevels;
typedef struct { float scale,x,y; } TempleViewport;
typedef struct { float x,y,w,h; } TempleRect;
enum TempleHit { TEMPLE_NONE,TEMPLE_LEFT,TEMPLE_RIGHT,TEMPLE_PREV,TEMPLE_PLAY,
    TEMPLE_NEXT,TEMPLE_SEEK,TEMPLE_VOLUME,TEMPLE_MOTION,TEMPLE_FULL,TEMPLE_CLOSE,TEMPLE_ROULETTE,TEMPLE_SKIN_NEXT };

static inline float temple_clamp(float x,float lo,float hi){
    return !isfinite(x)?lo:x<lo?lo:x>hi?hi:x;
}
static inline TempleLevels temple_analyse(const uint8_t *pcm,unsigned rate){
    TempleLevels result={{0},{0},{0}};
    if(!pcm||rate<1000||rate>44100)return result;
    float alpha=1.f-expf(-6.28318530718f*140.f/(float)rate);
    for(int channel=0;channel<2;channel++){
        float mean=0,energy=0,low=0,low_energy=0;
        for(int i=0;i<TEMPLE_SAMPLES;i++)mean+=((int)pcm[2*i+channel]-128)/128.f;
        mean/=TEMPLE_SAMPLES;
        for(int i=0;i<TEMPLE_SAMPLES;i++){
            float v=((int)pcm[2*i+channel]-128)/128.f;
            energy+=v*v;result.peak[channel]=fmaxf(result.peak[channel],fabsf(v));
            low+=alpha*(v-mean-low);low_energy+=low*low;
        }
        result.rms[channel]=sqrtf(energy/TEMPLE_SAMPLES);
        result.bass[channel]=sqrtf(low_energy/TEMPLE_SAMPLES);
    }
    return result;
}
static inline float temple_envelope(float current,float target,float seconds,float attack,float release){
    seconds=temple_clamp(seconds,0,.25f);
    current=temple_clamp(current,0,1);target=temple_clamp(target,0,1);
    float k=1.f-expf(-seconds/(target>current?attack:release));
    float result=current+(target-current)*k;
    return result<.0005f&&target==0?0:result;
}
static inline void temple_smooth(TempleLevels *shown,const TempleLevels *target,float seconds){
    for(int i=0;i<2;i++){
        shown->rms[i]=temple_envelope(shown->rms[i],target->rms[i],seconds,.10f,.32f);
        shown->peak[i]=temple_envelope(shown->peak[i],target->peak[i],seconds,.045f,.32f);
        shown->bass[i]=temple_envelope(shown->bass[i],target->bass[i],seconds,.065f,.16f);
    }
}
static inline float temple_db(float rms){
    return rms<=.01f||!isfinite(rms)?-40.f:temple_clamp(20.f*log10f(rms),-40,0);
}
static inline float temple_needle(float rms){return (temple_db(rms)+40)/40;}

// Visual-only soft knee above one 8-bit source step. Real source meters
// remain calibrated to their existing RMS dBFS scale.
static inline float temple_visual_drive(float sample,float knee){
    float above=temple_clamp(sample-1.f/128.f,0,1);
    return above/(above+knee);
}
static inline float temple_driver_motion(float bass,int woofer){
    return (woofer?11.f:4.f)*temple_visual_drive(bass,.052f);
}
static inline float temple_peak_light(float peak){
    return temple_visual_drive(peak,.10f);
}
static inline unsigned temple_tube_glow(float rms){
    return (unsigned)(52.f*temple_visual_drive(rms,.085f)+.5f);
}

static inline int temple_surface_ok(unsigned width,unsigned height){
    return width>0&&height>0&&width<=8192&&height<=8192&&
           (uint64_t)width*height<=16u*1024u*1024u;
}
static inline unsigned temple_menu_height(int fullscreen){return fullscreen?0:TEMPLE_MENU_HEIGHT;}
static inline TempleViewport temple_viewport(unsigned width,unsigned height){
    float scale=fminf(width/(float)TEMPLE_W,height/(float)TEMPLE_H);
    TempleViewport p={scale,(width-TEMPLE_W*scale)*.5f,(height-TEMPLE_H*scale)*.5f};
    return p;
}
static inline int temple_coords(TempleViewport p,float x,float y,float *out_x,float *out_y){
    if(p.scale<=0)return 0;
    *out_x=(x-p.x)/p.scale;*out_y=(y-p.y)/p.scale;
    return *out_x>=0&&*out_y>=0&&*out_x<TEMPLE_W&&*out_y<TEMPLE_H;
}
static inline TempleRect temple_box(float x,float y,float w,float h){TempleRect r={x,y,w,h};return r;}
// Drawing and interaction share this one logical-coordinate layout.
static inline TempleRect temple_rect(enum TempleHit hit){
    switch(hit){
    case TEMPLE_LEFT:return temple_box(58,141,207,306);
    case TEMPLE_RIGHT:return temple_box(1015,141,207,306);
    case TEMPLE_PREV:return temple_box(322,609,58,66);
    case TEMPLE_PLAY:return temple_box(389,602,76,80);
    case TEMPLE_NEXT:return temple_box(474,609,58,66);
    case TEMPLE_SEEK:return temple_box(557,658,391,21);
    case TEMPLE_VOLUME:return temple_box(1092,602,118,86);
    case TEMPLE_MOTION:return temple_box(941,26,111,35);
    case TEMPLE_FULL:return temple_box(1061,26,104,35);
    case TEMPLE_CLOSE:return temple_box(1174,26,68,35);
    case TEMPLE_ROULETTE:return temple_box(779,26,151,35);
    case TEMPLE_SKIN_NEXT:return temple_box(38,96,123,32);
    default:return temple_box(0,0,0,0);
    }
}
static inline enum TempleHit temple_hit(float x,float y){
    for(int i=TEMPLE_LEFT;i<=TEMPLE_SKIN_NEXT;i++){
        TempleRect r=temple_rect((enum TempleHit)i);
        if(x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h)return (enum TempleHit)i;
    }
    return TEMPLE_NONE;
}
// On ultrawide displays the right letterbox becomes a discovery card.
// In a regular window the exact same action sits in the artwork's header.
static inline int temple_roulette_side(TempleViewport p){
    return p.scale>0&&p.x/p.scale>=156.f;
}
static inline TempleRect temple_roulette_rect(TempleViewport p){
    if(!temple_roulette_side(p))return temple_rect(TEMPLE_ROULETTE);
    float margin=p.x/p.scale,w=fminf(228.f,margin-24.f);
    return temple_box(TEMPLE_W+(margin-w)*.5f,141,w,112);
}
static inline int temple_contains(TempleRect r,float x,float y){
    return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;
}
static inline enum TempleHit temple_hit_view(TempleViewport p,float x,float y,float *logical_x,float *logical_y){
    int inside=temple_coords(p,x,y,logical_x,logical_y);
    if(p.scale<=0)return TEMPLE_NONE;
    if(temple_contains(temple_roulette_rect(p),*logical_x,*logical_y))return TEMPLE_ROULETTE;
    if(!inside)return TEMPLE_NONE;
    enum TempleHit hit=temple_hit(*logical_x,*logical_y);
    return hit==TEMPLE_ROULETTE?TEMPLE_NONE:hit;
}
static inline unsigned temple_seek(float x){
    TempleRect r=temple_rect(TEMPLE_SEEK);
    return (unsigned)(temple_clamp((x-r.x)/r.w,0,1)*10000.f+.5f);
}
static inline unsigned temple_volume_drag(unsigned start,float delta_y){
    return (unsigned)(temple_clamp(start-delta_y*.7f,0,100)+.5f);
}
