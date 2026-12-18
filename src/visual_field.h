// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "visual_frame.h"
#include <math.h>
#include <string.h>

// The isolated renderer has no file, script, browser or networking interface.
// Accumulate light in a floating point buffer, with a second low-res glow pass.
typedef struct {float r,g,b;} Light;
enum { GLOW_W=FIELD_W/4, GLOW_H=FIELD_H/4 };
static Light field[FIELD_SIZE], glow[GLOW_W*GLOW_H];
static float field_time, field_spin;

static inline void illuminate(Light *p,Light color,float k){
    p->r+=k*color.r;p->g+=k*color.g;p->b+=k*color.b;
}
static inline void point(float x,float y,Light color,float intensity){
    if(!(x>=0 && x<FIELD_W-1 && y>=0 && y<FIELD_H-1))return;
    int i=(int)x,j=(int)y;
    float u=x-i,v=y-j;
    Light *p=field+j*FIELD_W+i;
    illuminate(p,color,intensity*(1-u)*(1-v));
    illuminate(p+1,color,intensity*u*(1-v));
    illuminate(p+FIELD_W,color,intensity*(1-u)*v);
    illuminate(p+FIELD_W+1,color,intensity*u*v);
}
static inline unsigned exposure(float light){
    return (unsigned)(255.f*light/(1.f+light));
}
static void finish_frame(uint32_t *pixels){
    memset(glow,0,sizeof(glow));
    for(int y=0;y<FIELD_H;y++)for(int x=0;x<FIELD_W;x++)
        illuminate(&glow[y/4*GLOW_W+x/4],field[y*FIELD_W+x],.0625f);
    // Two separable exponential blurs soften the quarter-size light map.
    for(int pass=0;pass<2;pass++){
        int stride=pass?GLOW_W:1, length=pass?GLOW_H:GLOW_W;
        for(int line=0;line<(pass?GLOW_W:GLOW_H);line++){
            Light *p=glow+(pass?line:line*GLOW_W);
            for(int d=-1;d<=1;d+=2){
                Light v={0};
                for(int n=0;n<length;n++){
                    Light *q=p+(d<0?length-1-n:n)*stride;
                    v.r+=.29f*(q->r-v.r);v.g+=.29f*(q->g-v.g);v.b+=.29f*(q->b-v.b);*q=v;
                }
            }
        }
    }
    for(int y=0;y<FIELD_H;y++)for(int x=0;x<FIELD_W;x++){
        int i=y*FIELD_W+x;
        Light p=field[i];illuminate(&p,glow[y/4*GLOW_W+x/4],.85f);
        pixels[i]=(exposure(p.r+.009f)<<16)|(exposure(p.g+.005f)<<8)|exposure(p.b+.031f);
    }
}
static void field_render(const FieldInput *in,uint32_t *pixels){
    const float tau=6.28318530718f;
    float bass=0,mid=0,high=0;
    for(int b=0;b<24;b++){
        float f=in->bands[b];
        if(b<5)bass=fmaxf(bass,f);
        else if(b<15)mid=fmaxf(mid,f);
        else high=fmaxf(high,f);
    }
    field_time+=.018f+.018f*mid;
    field_spin+=.004f+.016f*bass;
    float t=field_time,s=field_spin;
    const float w=.5f*FIELD_W/fmaxf(1,in->aspect),h=.5f*FIELD_H*fminf(1,in->aspect);
    for(int i=0;i<FIELD_SIZE;i++){
        field[i].r*=.76f;field[i].g*=.76f;field[i].b*=.76f;
    }
    for(int j=0;j<72;j++){
        float v=j/72.f,band=in->bands[j/3];
        float hue=3.6f+in->scene*1.92f+2.95f*v+.7f*sinf(.55f*t);
        float r=.5f+.5f*cosf(hue),g=.5f+.5f*cosf(hue-2.0944f),b=.5f+.5f*cosf(hue+2.0944f);
        Light color={r*r+.018f,g*g+.022f,b*b+.025f};
        float k=.41f+.47f*band+.14f*high;
        float phase=v*tau,tilt=.65f*sinf(t*.41f)+.6f*v;
        float ct=cosf(tilt),st=sinf(tilt),cs=cosf(s),sn=sinf(s);
        for(int i=0;i<1024;i++){
            float a=tau*i/1024.f,x,y;
            if(in->scene==0){
                // A twisted toroidal ribbon, projected with a rotating 3D tilt.
                float twist=3*a+t+.9f*sinf(a*2-t)+phase*.48f;
                float radius=.73f+(.32f+.22f*bass)*cosf(twist)+.14f*band;
                float u=radius*cosf(2*a),z=.53f*sinf(twist);
                float q=radius*sinf(2*a);
                float depth=1.1f/(1.3f+.35f*(q*st+z*ct));
                float p=q*ct-z*st;
                x=(u*cs-p*sn)*depth;y=(p*cs+u*sn)*depth;
            }else if(in->scene==1){
                // Six interlocking petals with independent spectral ripples.
                float wave=cosf(6*a+t*.31f+.7f*sinf(phase+t));
                float radius=.49f+.42f*v+.23f*wave+.13f*cosf(12*a+phase-t)+.18f*bass+.09f*band;
                float angle=a-s+.09f*sinf(6*a+phase+t);
                x=cosf(angle)*radius;y=sinf(angle)*radius;
            }else{
                // Travel through a curved tunnel of rippling rings.
                float d=v-.13f*t;d-=floorf(d);
                float radius=(.16f+.08f*bass)/(1.05f-d);
                float angle=a+.8f*d+s;
                radius*=1+.17f*cosf(5*a+4*d-t)+.14f*band;
                x=radius*cosf(angle)+.48f*(1-d)*sinf(t*.74f+3*d);
                y=radius*sinf(angle)+.32f*(1-d)*cosf(t*.45f+2*d);
            }
            float glint=.56f+.44f*cosf(a*5+phase-t*2);
            point(FIELD_W*.5f+x*w,FIELD_H*.5f+y*h,color,k*(.42f+glint*glint)*(in->scene==2?(.5f+2.1f*(x*x+y*y)):1));
        }
    }
    finish_frame(pixels);
}
