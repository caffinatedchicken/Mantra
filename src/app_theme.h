// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void theme_dialog(HWND window);
COLORREF theme_ink(void);
COLORREF theme_surface(void);
COLORREF theme_background(void);
int theme_type(LOGFONTW *type);
void lyrics_theme(void);
#ifdef __cplusplus
}
#endif
