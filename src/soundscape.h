/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <string.h>
#include "scene_clip.h"
#include <stddef.h>
#include "chant.h"
#include "world.h"
enum { SC_MASTER,SC_OCEAN,SC_NOISE,SC_TONE,SC_BASE,SC_DELTA,SC_RAIN,SC_THUNDER,SC_HUM,SC_HALL,
       SC_WIND,SC_BIRDS,SC_GLASS,SC_SCRATCH,SC_ACTIVITY,SC_CLIP,SC_FADE,
       SC_MONK,SC_CHOIR,SC_DEEP,SC_MUSIC,SC_ROOM,SC_ECHO,
       SC_SUB,SC_BASS,SC_WARMTH,SC_CLARITY,SC_TREBLE,SC_AIR,SC_COUNT };
enum { SC_PINK,SC_BROWN,SC_WHITE };
enum { SC_STEADY,SC_GROVE,SC_PREVIEW,SC_PROGRAMS };
static const int scene_seconds[SC_PROGRAMS]={0,45*60,90};
typedef struct {int value[17],colour,program; wchar_t clip[CLIP_NAME];} SceneClipMixV1;
typedef struct {int value[SC_COUNT],colour,program; wchar_t clip[CLIP_NAME]; ChantOptions chant; WorldMix world;} SceneMix;
static const SceneMix at_anchor={{55,65,48,30,200,600,0,0,0,0,0,0,0,0,50,35,10},SC_PINK,SC_STEADY,{0},CHANT_DEFAULT(CH_OFF)};
static const SceneMix stone_hall={{48,0,14,0,200,600,0,0,36,65,0,0,0,0,50,35,10},SC_BROWN,SC_STEADY,{0},CHANT_DEFAULT(CH_OFF)};
static const SceneMix sacred_grove={{46,0,22,0,200,600,35,25,0,0,58,27,42,37,42,35,10},SC_BROWN,SC_GROVE,{0},CHANT_DEFAULT(CH_OFF)};
static const SceneMix sunken_abbey={{48,0,0,0,200,600,0,0,0,0,0,0,0,0,50,35,10,
                                    53,48,50,46,64,18},SC_BROWN,SC_STEADY,{0},CHANT_DEFAULT(CH_OFF)};
static const SceneMix chakra_meditation={{52,0,0,0,200,600,0,0,0,0,0,0,0,0,50,35,10,
                                         0,0,12,15,43,0},SC_BROWN,SC_STEADY,{0},CHANT_DEFAULT(CH_ALL)};
static int scene_min(int i){return i>=SC_SUB?-12:i==SC_BASE?80:i==SC_DELTA?100:0;}
static int scene_max(int i){return i>=SC_SUB?12:i==SC_FADE?20:i==SC_BASE?600:i==SC_DELTA?4000:100;}
static int scene_valid(const SceneMix *mix){
    for(int i=0;i<SC_COUNT;i++)
        if(mix->value[i]<scene_min(i) || mix->value[i]>scene_max(i))return 0;
    return world_valid(&mix->world) && chant_valid(&mix->chant) && (!mix->clip[0] || clip_name_valid(mix->clip)) && mix->colour>=SC_PINK && mix->colour<=SC_WHITE &&
           mix->program>=0 && mix->program<SC_PROGRAMS;
}
// MixesV1 originally held ten sliders followed by the noise colour.
static int scene_decode(SceneMix *out,const void *bytes,size_t size){
    SceneMix mix=at_anchor;
    if(size==sizeof(mix))memcpy(&mix,bytes,size);
    else if(size==offsetof(SceneMix,world))memcpy(&mix,bytes,size); // 0.58
    // The first Music & EQ build ended after the aligned clip name.
    else if(size==offsetof(SceneMix,chant))memcpy(&mix,bytes,size);
    else if(size==sizeof(SceneClipMixV1)){
        SceneClipMixV1 old;
        memcpy(&old,bytes,sizeof(old));
        memcpy(mix.value,old.value,sizeof(old.value));
        mix.colour=old.colour;mix.program=old.program;
        memcpy(mix.clip,old.clip,sizeof(old.clip));
    }else if(size==17*sizeof(int)){
        int grove[17];
        memcpy(grove,bytes,size);
        memcpy(mix.value,grove,15*sizeof(int));
        mix.colour=grove[15];mix.program=grove[16];
    }else if(size==11*sizeof(int)){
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
    unsigned revision,clip_revision;
    struct ScSynth *live; // Owned by play_scene, snapshots require the exclusive lock.
    unsigned live_revision;
    SceneClip clip;
    BOOL preview;
    WCHAR device[1024];
    HANDLE stop;
    LONG running,elapsed,chant_slot;
} ScenePlayer;
#ifdef __cplusplus
extern "C" {
#endif
DWORD WINAPI play_scene(void *context);
void scene_export_open(HWND owner,ScenePlayer *player);
#ifdef __cplusplus
}
#endif
#endif
