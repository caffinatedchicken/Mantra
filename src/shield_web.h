/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { ROUTE_BLOCKED, ROUTE_SYSTEM, ROUTE_ADAPTER, ROUTE_CLUCKIFY } ShieldRoute;
// Filesystem access gets a lease only in ordinary mode. Neither protected
// mode may follow arbitrary paths. Only adapter mode may open a share.
LONG shield_begin_adapter_io(GUID *adapter);
ShieldRoute shield_https_mode(GUID *adapter,HANDLE *lease);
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
