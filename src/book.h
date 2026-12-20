// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book_voice.h"
#include "book_timeline.h"
#include "scene_clip.h"
enum { BOOK_LOADING, BOOK_WAITING, BOOK_PLAYING, BOOK_FINISHED, BOOK_ERROR };
enum { BOOK_CHUNK=30 };
typedef struct {
    WCHAR path[MAX_PATH],device[1024];
    HANDLE stop,wake;
    SRWLOCK lock;
    unsigned duration,position,chapter[BOOK_CHAPTERS],count;
    WCHAR title[BOOK_CHAPTERS][BOOK_TITLE],identity[80];
    unsigned speed,rewind_seconds;
    unsigned revision,target;
    int state,volume,paused;
    VoiceTone tone;
    SceneClip next;
    BOOL last;
    const WCHAR *failure;
} BookPlayer;
#ifdef __cplusplus
extern "C" {
#endif
DWORD WINAPI book_decode(void *context);
DWORD WINAPI book_render(void *context);
#ifdef __cplusplus
}
#endif
