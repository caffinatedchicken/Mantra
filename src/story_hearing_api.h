// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story_suggest.h"
enum { HEAR_MAX_FILES=64 };
typedef struct {
    WCHAR identity[80],model[MAX_PATH],vad[MAX_PATH],brain_model[MAX_PATH],files[HEAR_MAX_FILES][MAX_PATH];
    unsigned duration,language,threads,file_count,existing_count,existing[128],next_chunks;
    int local_book,brain_on;
} HearingConfig;
typedef struct {
    uint64_t revision;
    unsigned done,total,analysed,ready,waiting,segments,dropped;
    int error,brain_on;
    unsigned brain_pending;
} HearingPreview;
typedef struct {
    WCHAR status[240],model_hash[65],vad_hash[65],brain_hash[65];
    uint64_t model_bytes,vad_bytes,brain_bytes;
    unsigned done,total,elapsed,eta,segments,dropped;
    int running,paused,success;
} HearingStatus;
#ifdef __cplusplus
extern "C" {
#endif
int hearing_start(const HearingConfig*);
int hearing_brain_eval(const WCHAR*,const WCHAR*);
void hearing_status(HearingStatus*);
void hearing_pause(int);
void hearing_cancel(void);
void hearing_shutdown(void);
int hearing_request_saved(const WCHAR*,unsigned);
int hearing_preview_status(const WCHAR*,unsigned,HearingPreview*);
int hearing_result(const WCHAR*,unsigned,StoryProposal*,size_t,HearingPreview*);
int hearing_delete(const WCHAR*,unsigned);
#ifdef __cplusplus
}
#endif
