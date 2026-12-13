/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "roulette.h"
#ifdef __cplusplus
extern "C" {
#endif
int listening_open(void);
int listening_enabled(void);
int listening_enable(int);
int listening_clear(void);
int listening_load(Roulette *);
int listening_mark(Roulette *,int,int favourite);
void listening_tick(const wchar_t *path,const wchar_t *artist,unsigned generation,
                    unsigned rate,uint64_t frame,uint64_t total,uint64_t now_ms);
void listening_seek(void);
void listening_finish(void);
int listening_inspect(void (*append)(const wchar_t*,void*),void*);
#ifdef __cplusplus
}
#endif
