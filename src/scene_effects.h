/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "equalizer.h"

// Dedicated histories, shared coefficients and linked stereo limiter with
// the music EQ. Never read or write the music player's settings.
enum { SC_BLEND=SC_RATE/50 };
typedef struct {EqStage current,old;unsigned remaining;} ScEq;
static void sc_eq_target(ScEq *eq,const SceneMix *mix,int initial){
    if(eq->remaining)return;
    const int bands[]={0,1,3,6,8,9};
    EqSettings next={0};
    next.enabled=1;
    for(int i=SC_SUB;i<SC_COUNT;i++)next.band[bands[i-SC_SUB]]=mix->value[i];
    if(!initial && !memcmp(&next,&eq->current.settings,sizeof(next)))return;
    eq->old=eq->current;
    eq_configure(&eq->current,&next,SC_RATE);
    if(!initial)eq->remaining=SC_BLEND;
}
static void sc_eq_tick(ScEq *eq,double pair[2]){
    double original[2]={pair[0],pair[1]};
    if(eq_processing(&eq->current))eq_frame(&eq->current,original,pair,2,1.0);
    if(eq->remaining){
        double previous[2]={original[0],original[1]};
        if(eq_processing(&eq->old))eq_frame(&eq->old,original,previous,2,1.0);
        double fraction=(double)--eq->remaining/SC_BLEND;
        for(int k=0;k<2;k++)pair[k]+=(previous[k]-pair[k])*fraction;
    }
}

typedef struct {
    float delay[2][44500];
    unsigned at[2];
    double low[2];
} ScEcho;
typedef struct {
    float line[8][4760];
    unsigned at[8];
    double damp[8],low[2];
} ScRoom;
typedef struct {ScEcho echo;ScRoom room;int echoOn,roomOn;} ScSpace;
// Only the room sends are filtered. Leave the direct signal uncoloured.
static void sc_room(ScRoom *room,double send[2],double pair[2],double level){
        // Eight unequal reflection paths with orthogonal feedback. Each
        // pass loses high frequencies faster than the body of the sound.
        static const unsigned lens[]={2017,2357,2689,3037,3343,3733,4211,4751};
        double taps[8],sum=0,wet[2]={0};
        for(int k=0;k<2;k++){
            room->low[k]+=.014*(send[k]-room->low[k]);
            send[k]-=room->low[k];
        }
        for(int i=0;i<8;i++){
            double x=room->line[i][room->at[i]];
            wet[i&1]+=(i&2)?-x:x;
            room->damp[i]+=.45*(x-room->damp[i]);
            taps[i]=.74*x+.26*room->damp[i];
            sum+=taps[i];
        }
        for(int i=0;i<8;i++){
            double x=.936*(taps[i]-.25*sum)+.25*send[i&1];
            room->line[i][room->at[i]]=(float)x;
            if(++room->at[i]==lens[i])room->at[i]=0;
        }
        for(int k=0;k<2;k++)pair[k]+=wet[k]*level;
}
static void sc_space(ScSpace *space,const double *p,double send[2],double pair[2]){
    ScEcho *echo=&space->echo;
    if(p[SC_ECHO]){
        space->echoOn=1;
        double taps[2]={echo->delay[0][echo->at[0]],echo->delay[1][echo->at[1]]};
        for(int k=0;k<2;k++){
            double x=send[1-k]+.49*taps[1-k];
            echo->low[k]+=.285*(x-echo->low[k]);
            echo->delay[k][echo->at[k]]=(float)echo->low[k];
            if(++echo->at[k]==(k?44496u:33312u))echo->at[k]=0;
            double wet=taps[k]*p[SC_ECHO]*.006;
            pair[k]+=wet;
        }
        for(int k=0;k<2;k++)send[k]+=taps[k]*p[SC_ECHO]*.005;
    }else if(space->echoOn){
        memset(echo,0,sizeof(*echo));space->echoOn=0;
    }
    ScRoom *room=&space->room;
    if(p[SC_ROOM]){
        space->roomOn=1;
        sc_room(room,send,pair,p[SC_ROOM]*.010);
    }else if(space->roomOn){
        memset(room,0,sizeof(*room));space->roomOn=0;
    }
}
