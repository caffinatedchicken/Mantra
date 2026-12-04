/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
BOOL shield_allow_web(HWND owner);
void close_visual_for_shield(void);
void close_lyrics_for_shield(void);
#ifdef __cplusplus
}
#endif
