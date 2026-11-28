// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdio.h>
#include "skin_palette.h"
typedef struct {unsigned face;SkinPalette colors;} SavedFace;
static int read_face(const char *text,SavedFace *out){
    SavedFace s=*out;char extra;
    if(sscanf(text,"MANTRA-SKIN-2 %1u %3u %3u %3u %c",&s.face,&s.colors.bg,&s.colors.display,&s.colors.button,&extra)!=4 &&
       sscanf(text,"MANTRA-SKIN-1 %3u %3u %3u %c",&s.colors.bg,&s.colors.display,&s.colors.button,&extra)!=3)return 0;
    if(s.face>=4 || !skin_valid(s.colors))return 0;
    *out=s;return 1;
}
