/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <wchar.h>
#include <stdint.h>
#include <string.h>

// Persist numeric IDs, never pointers, renderer clocks or chapter text.
// Append new sounds to this table to keep existing mixes stable.
enum { WF_SLOTS=12 };
enum { W_LEVEL,W_ACTIVITY,W_INTENSITY,W_DISTANCE,W_PAN,W_VARIATION,W_REVERB,W_FADE_IN,W_FADE_OUT,W_PARAMS };
enum { W_NONE,W_WIND,W_RIVER,W_FALLS,W_FOREST,W_LEAVES,W_TRAIL,W_STONE,W_STORM,W_SEA,W_BIRD,
    W_TAVERN,W_FIRE,W_FORGE,W_MARKET,W_HOOF,W_WOOD,W_DRAGON,W_ROAR,W_PORTAL,W_CRYSTAL,W_SPRITE,
    W_WHISPER,W_HEART,W_CHAIN,W_DOOR,W_DRONE,W_SHIP,W_REACTOR,W_MACHINE,W_CITY,W_ALIEN,
    W_FRIDGE,W_LIGHT,W_CART,W_VENT,W_PA,W_RUIN,W_BELL,W_BOWL,W_DRUM,W_TEMPLE,W_CHANT,W_DRIP,W_SOUNDS };
typedef struct {int kind,intermittent,v[W_PARAMS];} WorldLayer;
typedef struct {WorldLayer layer[WF_SLOTS];int enabled,atmos,effects,score,duck;} WorldMix;
static int world_event(int k){
    switch(k){
    case W_TRAIL:case W_STONE:case W_BIRD:case W_FORGE:case W_HOOF:case W_WOOD:case W_ROAR:
    case W_CRYSTAL:case W_SPRITE:case W_WHISPER:case W_HEART:case W_CHAIN:case W_DOOR:case W_CART:
    case W_PA:case W_BELL:case W_BOWL:case W_DRUM:case W_DRIP:return 1;
    default:return 0;
    }
}
static int world_max(int i){return i>=W_FADE_IN?150:100;}
static int world_valid(const WorldMix *m){
    if((unsigned)m->enabled>1 || (unsigned)m->atmos>100 || (unsigned)m->effects>100 ||
       (unsigned)m->score>100 || (unsigned)m->duck>100)return 0;
    for(int j=0;j<WF_SLOTS;j++){
        const WorldLayer *l=m->layer+j;
        if((unsigned)l->kind>=W_SOUNDS || (unsigned)l->intermittent>1)return 0;
        for(int i=0;i<W_PARAMS;i++)
            if(l->v[i]<(i==W_PAN?-100:0) || l->v[i]>world_max(i))return 0;
    }
    return 1;
}
static void world_enable(WorldMix *m){
    if(!m->enabled){m->enabled=1;m->atmos=85;m->effects=70;m->score=100;m->duck=45;}
}
static int world_add(WorldMix *m,int kind,int level,int pan){
    if(kind<1 || kind>=W_SOUNDS)return -1;
    for(int i=0;i<WF_SLOTS;i++)if(!m->layer[i].kind){
        world_enable(m);
        WorldLayer l={kind,world_event(kind),{level,45,46,25,pan,55,18,25,40}};
        m->layer[i]=l;
        return i;
    }
    return -1;
}
enum { WP_FOREST,WP_HORROR,WP_WALK,WP_PASS,WP_CRYPT,WP_TAVERN,WP_OCEAN,WP_STORE,WP_SHIP,WP_TEMPLE,
       WP_MAGIC,WP_RIVER,WP_VILLAGE,WP_SILENCE,WP_COUNT };
static const wchar_t *const world_names[WP_COUNT]={
    L"Forest",L"Horror",L"Walk",L"Mountain",L"Crypt",L"Tavern",L"Ocean",L"Supermarket",
    L"Starship",L"Temple",L"Magic",L"River",L"Village",L"Silence"
};
static void world_profile(WorldMix *m,int id,int weight){
    static const int sounds[WP_COUNT][4]={
        {W_FOREST,W_LEAVES,W_BIRD},{W_DRONE,W_DOOR,W_WHISPER},{W_TRAIL,W_WIND},
        {W_WIND,W_STORM,W_STONE},{W_RUIN,W_DRIP,W_DRONE},{W_FIRE,W_TAVERN,W_WOOD},
        {W_SEA,W_WIND,W_WOOD},{W_FRIDGE,W_VENT,W_LIGHT,W_CART},{W_SHIP,W_REACTOR,W_MACHINE},
        {W_TEMPLE,W_BOWL,W_CHANT},{W_FOREST,W_CRYSTAL,W_SPRITE},{W_RIVER,W_RIVER},
        {W_MARKET,W_HOOF,W_FORGE},{0}
    };
    // Mix for each scene, independently of slot order. Leave headroom for
    // overlapping chapters and keep short details above the room noise.
    static const int levels[WP_COUNT][4]={
        {62,39,48},{52,55,43},{46,46},{48,35,36},{49,48,31},{54,50,54},
        {45,32,55},{55,34,32,44},{52,39,34},{47,40,28},{59,37,48},
        {34,34},{51,38,32},{0}
    },pan[]={-14,32,-40,48};
    world_enable(m);
    if((unsigned)id>=WP_COUNT)return;
    for(int j=0;j<4 && sounds[id][j];j++){
        // River-06: two independent currents. Equal-power pan at +/-70
        // sends about 0.92 to the near ear and 0.39 to the other.
        int position=id==WP_RIVER?(j?70:-70):pan[j];
        int i=world_add(m,sounds[id][j],levels[id][j]*weight/100,position);
        if(i<0)break;
        WorldLayer *l=&m->layer[i];
        if(id==WP_CRYPT || id==WP_TEMPLE)l->v[W_REVERB]=76;
        if(world_event(l->kind) && l->kind!=W_TRAIL){l->v[W_ACTIVITY]=46;l->v[W_DISTANCE]=32;}
        if(l->kind==W_WHISPER || l->kind==W_CART)l->v[W_ACTIVITY]=9;
    }
}
