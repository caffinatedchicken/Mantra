// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "book_voice.h"
#include "book_timeline.h"
#include "scene_clip.h"
#include "story_plan.h"
enum { BOOK_LOADING, BOOK_WAITING, BOOK_PLAYING, BOOK_FINISHED, BOOK_ERROR };
enum { BOOK_CHUNK=30 };
enum { SHELF_NONE, SHELF_CHECK, SHELF_ONLINE, SHELF_OFFLINE, SHELF_LOCKED, SHELF_CONFLICT,
       SHELF_CHANGED, SHELF_DONE, SHELF_STORAGE, SHELF_MARKS, SHELF_BUSY };
enum { SYNC_NOW=0, SYNC_PC, SYNC_PHONE, SYNC_RESTART, SYNC_RESUME, SYNC_RETRY };
typedef struct {
    WCHAR path[MAX_PATH],device[1024],stream[80];
    HANDLE stop,wake,shelfEvent;
    int shelf,decision;
    BOOL hold,refreshMarks;
    unsigned remoteMs,localMs,navigation;
    uint64_t listened;
    SRWLOCK storyLock;
    StoryPlan *score;
    StoryLevels levels;
    SRWLOCK markLock;
    SRWLOCK lock;
    unsigned duration,position,chapter[BOOK_CHAPTERS],count;
    WCHAR title[BOOK_CHAPTERS][BOOK_TITLE],identity[80];
    unsigned speed,rewind_seconds;
    unsigned revision,target,waitingSegment;
    WCHAR streamError[144];
    int state,volume,paused;
    VoiceTone tone;
    SceneClip next;
    BOOL last;
    const WCHAR *failure;
} BookPlayer;
#ifdef __cplusplus
extern "C" {
#endif
BOOL shelf_browser(HWND h,WCHAR *path,WCHAR *stream);
DWORD WINAPI book_decode(void *context);
DWORD WINAPI book_render(void *context);
#ifdef __cplusplus
}
#endif
