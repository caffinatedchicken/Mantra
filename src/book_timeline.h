// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// Positions are always source milliseconds. Only the listening-time display
// and the mapping from rendered frames depend on the speed (percent).
enum { BOOK_CHAPTERS=1024, BOOK_TITLE=128, BOOK_MARKS=128, BOOK_NAME=65 };
typedef struct {unsigned start,end,row;} BookSpan;
static BookSpan book_span(const unsigned *starts,unsigned count,unsigned duration,unsigned at){
    BookSpan s={0,duration,count};
    if(!count || at<starts[0]){
        if(count)s.end=starts[0];
        return s;
    }
    unsigned lo=0,hi=count;
    while(lo+1<hi){
        unsigned mid=(lo+hi)/2;
        if(starts[mid]<=at)lo=mid;else hi=mid;
    }
    s.row=lo;s.start=starts[lo];
    if(hi<count)s.end=starts[hi];
    return s;
}
static unsigned book_left(unsigned ms,unsigned speed){
    return (ms+10*speed-1)/(10*speed);
}
static unsigned book_resume(unsigned seconds,unsigned duration,unsigned rewind_seconds){
    return seconds>=((duration+999)/1000) || seconds<=rewind_seconds?0:(seconds-rewind_seconds)*1000;
}
static unsigned book_elapsed(uint64_t frames,unsigned rate,unsigned speed){
    return (unsigned)(frames*10*speed/rate);
}
