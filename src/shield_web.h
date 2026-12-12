/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
// A request either receives a protected adapter, or owns a lease on the
// unprotected mode until its native session (including response body) closes.
LONG shield_request_mode(GUID *adapter,HANDLE *unprotected_lease);
void shield_trace_web(const char *event,LONG result);
BOOL shield_mark_runtime(WCHAR ticket[40]);
void shield_runtime_exited(const WCHAR *ticket);
BOOL shield_allow_web(HWND owner);
void close_visual_for_shield(void);
void close_lyrics_for_shield(void);
#ifdef __cplusplus
}
#endif
