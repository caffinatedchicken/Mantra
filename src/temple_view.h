// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
typedef struct {
    WCHAR title[256],artist[256];
    unsigned volume,fraction,elapsed_seconds,duration_seconds;
    BOOL playing,seekable;
} TemplePlayback;
enum { TEMPLE_COMMAND_PREV=1,TEMPLE_COMMAND_PLAY,TEMPLE_COMMAND_NEXT,
       TEMPLE_COMMAND_VOLUME,TEMPLE_COMMAND_SEEK,TEMPLE_COMMAND_LIBRARY,TEMPLE_COMMAND_ROULETTE,TEMPLE_COMMAND_NEXT_SKIN };
#ifdef __cplusplus
extern "C" {
#endif
BOOL temple_open(HWND owner,unsigned skin);
BOOL temple_input_target(HWND target);
void temple_resize(HWND owner);
void temple_close(void);
void temple_playback(TemplePlayback*);
void temple_command(unsigned command,unsigned value);
void temple_capture(BOOL enable);
BOOL temple_snapshot(BYTE *out,unsigned *seen,unsigned *rate);
#ifdef __cplusplus
}
#endif
