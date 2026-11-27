/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {unsigned track; uint64_t end, total;} PitchPosition;
typedef unsigned (*PitchRead)(void *,int32_t *,PitchPosition *);
typedef struct PitchStream PitchStream;
PitchStream *pitch_open(unsigned rate,unsigned channels,unsigned frames,unsigned valid);
int pitch_read(PitchStream *,int hz,PitchRead,void *,int32_t *,PitchPosition *);
void pitch_close(PitchStream *);
#ifdef __cplusplus
}
#endif
