/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "discovery.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Roulette Roulette;
Roulette *roulette_create(void);
/* Set before scanning to exclude reparse points even without VPN Lock. */
void roulette_local_only(Roulette *);
void roulette_retain(Roulette *);
void roulette_cancel(Roulette *);
void roulette_free(Roulette *);
int roulette_remote(Roulette *,const wchar_t *key,const char *id,const char *title,const wchar_t *label,const char *genre);
const wchar_t *roulette_server(const Roulette *,int);
const char *roulette_album_id(const Roulette *,int);
int roulette_root(Roulette *,const wchar_t *);
int roulette_scan(Roulette *,int (*cancelled)(void));
void roulette_resolution(const Roulette *,int,unsigned *,unsigned *);
int roulette_count(const Roulette *);
int roulette_genres(const Roulette *);
const char *roulette_genre(const Roulette *,int);
int roulette_discover(const Roulette *,const DiscoveryFilter *,int previous,int64_t now,unsigned *seed);
const char *roulette_edition_id(const Roulette *,int);
const char *roulette_artist(const Roulette *,int);
ListeningStats roulette_get_stats(const Roulette *,int);
void roulette_stats(Roulette *,int,ListeningStats);
void roulette_remote_details(Roulette *,int library,const char *artist,int year);
int roulette_draw(const Roulette *,int genre,int previous,unsigned *seed);
const char *roulette_title(const Roulette *,int);
const wchar_t *roulette_art(const Roulette *,int,uint64_t *,unsigned *);
const wchar_t *roulette_path(const Roulette *,int);
#ifdef __cplusplus
}
#endif
