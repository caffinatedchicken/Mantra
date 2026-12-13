/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
enum DiscoveryMode { D_CLASSIC,D_NEVER,D_RARE,D_FORGOTTEN,D_ARTISTS,D_DECADES,D_HIGH_RES,D_VINYL,D_COMPLETE,D_SURPRISE };
enum LibraryKind { D_ANY_LIBRARY,D_LOCAL,D_AMPACHE,D_NAVIDROME };
enum MediumKind { D_ANY_MEDIUM,D_CD,D_RECORD,D_SACD,D_UNKNOWN };
typedef struct {
    int mode,genre,library,medium,year,decade,bits,rate;
    int min_count,max_count; /* -1 means no upper bound. */
    int64_t played_before,played_after,exclude_played_since,exclude_drawn_since;
    const char *artist,*exclude_artist,*exclude_album,*subgenre;
} DiscoveryFilter;
typedef struct { uint64_t plays,seconds,completed;int64_t last_play,last_draw;int favourite; } ListeningStats;
