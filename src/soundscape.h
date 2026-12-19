/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
enum { SC_MASTER,SC_OCEAN,SC_NOISE,SC_TONE,SC_BASE,SC_DELTA,SC_RAIN,SC_THUNDER,SC_HUM,SC_HALL,SC_COUNT };
enum { SC_PINK,SC_BROWN,SC_WHITE };
typedef struct {int value[SC_COUNT],colour;} SceneMix;
static const SceneMix at_anchor={{55,65,48,30,200,600,0,0,0,0},SC_PINK};
static const SceneMix stone_hall={{48,0,14,0,200,600,0,0,36,65},SC_BROWN};
static int scene_min(int i){return i==SC_BASE?80:i==SC_DELTA?100:0;}
static int scene_max(int i){return i==SC_BASE?600:i==SC_DELTA?4000:100;}
static int scene_valid(const SceneMix *mix){
    for(int i=0;i<SC_COUNT;i++)
        if(mix->value[i]<scene_min(i) || mix->value[i]>scene_max(i))return 0;
    return mix->colour>=SC_PINK && mix->colour<=SC_WHITE;
}
#ifdef _WIN32
typedef struct {
    SRWLOCK lock;
    SceneMix mix;
    WCHAR device[1024];
    HANDLE stop;
    LONG running;
} ScenePlayer;
DWORD WINAPI play_scene(void *context);
#endif
