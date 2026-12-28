// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>

enum { TEMPLE_SKIN_GOLD,TEMPLE_SKIN_GROVE,TEMPLE_SKIN_CRYPT,TEMPLE_SKIN_ASTRAL,TEMPLE_SKIN_COUNT };
typedef struct {
    unsigned resource;
    const wchar_t *name,*subtitle;
    uint32_t metal,accent,tube;
    float valve_x[2],valve_y,rx,ry;
} TempleSkin;

// Bundled art shares the logical layout. Glow bounds follow each illustration.
static const TempleSkin temple_skins[TEMPLE_SKIN_COUNT]={
    {2403,L"Golden Temple",L"G O L D E N  T E M P L E",0xe6b35d,0xb16aed,0xffba52,{360,919},367,24,31},
    {2404,L"Emerald Grove",L"E M E R A L D  G R O V E",0xc6d8a0,0x4ac88a,0x91f3a5,{360,919},366,22,32},
    {2405,L"Crimson Crypt",L"C R I M S O N  C R Y P T",0xd8c6c4,0xe34969,0xff544e,{360,919},366,22,32},
    {2406,L"Astral Roost",L"A S T R A L  R O O S T",0xa2d9f4,0x8e75ef,0x8be5ff,{360,919},366,22,32}
};
static inline int temple_skin_valid(unsigned id){return id<TEMPLE_SKIN_COUNT;}
static inline const TempleSkin *temple_skin(unsigned id){
    return &temple_skins[temple_skin_valid(id)?id:TEMPLE_SKIN_GOLD];
}
static inline unsigned temple_skin_next(unsigned id){
    return temple_skin_valid(id)?(id+1)%TEMPLE_SKIN_COUNT:(unsigned)TEMPLE_SKIN_GOLD;
}
// Reuse the proven geometry/shading, keeping neutral colors and the original
// Golden Temple palette intact. Preserve peak intensity and use the original
// warm/cool distinction for metal versus accent.
static inline uint32_t temple_skin_tint(unsigned id,uint32_t rgb){
    if(!temple_skin_valid(id)||id==TEMPLE_SKIN_GOLD)return rgb;
    const TempleSkin *skin=temple_skin(id);
    unsigned r=(rgb>>16)&255u,g=(rgb>>8)&255u,b=rgb&255u;
    unsigned low=r<g?r:g;low=low<b?low:b;
    unsigned high=r>g?r:g;high=high>b?high:b;
    uint32_t tint=b>g?skin->accent:skin->metal;
    unsigned tr=(tint>>16)&255u,tg=(tint>>8)&255u,tb=tint&255u;
    unsigned top=tr>tg?tr:tg;top=top>tb?top:tb;
    unsigned span=high-low;
    return ((low+span*tr/top)<<16)|((low+span*tg/top)<<8)|(low+span*tb/top);
}
