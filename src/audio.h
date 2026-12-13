/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#include "equalizer.h"
#define WM_ALBUM_POSITION (WM_APP+4)
#define WM_AUDIO (WM_APP+1)
#define WM_OFFER_96 (WM_APP+3)
#define WM_TRACK_ENDED (WM_APP+2)
typedef struct {
    HWND window;
    HANDLE stop;
    LONG paused, tuning, volume;
    unsigned base_index;
    unsigned seek_fraction; /* 0..10000 of source track */
    SRWLOCK progress_lock;
    unsigned progress_track, progress_rate;
    ULONGLONG progress_frame, progress_total;
    SRWLOCK eq_lock;
    LONG eq_rate;
    EqSettings eq;
    int shared, convert, always96, repeat_one;
    wchar_t **following;
    unsigned following_count;
    unsigned generation;
    wchar_t file[32768], device[1024], label[256];
} Playback;
typedef struct { unsigned generation; wchar_t text[1400]; } Notice;
DWORD WINAPI play_audio(void *argument);
