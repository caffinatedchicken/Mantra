/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <string.h>
enum { SC_MASTER,SC_OCEAN,SC_NOISE,SC_TONE,SC_BASE,SC_DELTA,SC_RAIN,SC_THUNDER,SC_HUM,SC_HALL,
       SC_WIND,SC_BIRDS,SC_GLASS,SC_SCRATCH,SC_ACTIVITY,SC_COUNT };
enum { SC_PINK,SC_BROWN,SC_WHITE };
enum { SC_STEADY,SC_GROVE,SC_PREVIEW,SC_PROGRAMS };
static const int scene_seconds[SC_PROGRAMS]={0,45*60,90};
typedef struct {int value[SC_COUNT],colour,program;} SceneMix;
static const SceneMix at_anchor={{55,65,48,30,200,600,0,0,0,0,0,0,0,0,50},SC_PINK,SC_STEADY};
static const SceneMix stone_hall={{48,0,14,0,200,600,0,0,36,65,0,0,0,0,50},SC_BROWN,SC_STEADY};
static const SceneMix sacred_grove={{46,0,22,0,200,600,35,25,0,0,58,27,42,37,42},SC_BROWN,SC_GROVE};
static int scene_min(int i){return i==SC_BASE?80:i==SC_DELTA?100:0;}
static int scene_max(int i){return i==SC_BASE?600:i==SC_DELTA?4000:100;}
static int scene_valid(const SceneMix *mix){
    for(int i=0;i<SC_COUNT;i++)
        if(mix->value[i]<scene_min(i) || mix->value[i]>scene_max(i))return 0;
    return mix->colour>=SC_PINK && mix->colour<=SC_WHITE &&
           mix->program>=0 && mix->program<SC_PROGRAMS;
}
// MixesV1 originally held ten sliders followed by the noise colour.
static int scene_decode(SceneMix *out,const void *bytes,size_t size){
    SceneMix mix=at_anchor;
    if(size==sizeof(mix))memcpy(&mix,bytes,size);
    else if(size==11*sizeof(int)){
        int legacy[11];
        memcpy(legacy,bytes,size);
        memcpy(mix.value,legacy,10*sizeof(int));
        mix.colour=legacy[10];
    }else return 0;
    if(!scene_valid(&mix))return 0;
    *out=mix;
    return 1;
}
#ifdef _WIN32
typedef struct {
    SRWLOCK lock;
    SceneMix mix;
    unsigned revision;
    WCHAR device[1024];
    HANDLE stop;
    LONG running,elapsed;
} ScenePlayer;
DWORD WINAPI play_scene(void *context);
#endif
