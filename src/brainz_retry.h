// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
inline bool retryable_musicbrainz_status(unsigned status){
    return status==429 || status==502 || status==503;
}
struct BrainzBusy {
    unsigned status=0;
    std::wstring retry_after;
};
template<class Fetch,class Wait>
bool retry_musicbrainz(Fetch fetch,Wait wait){
    for(unsigned attempt=0;;++attempt){
        BrainzBusy busy;
        if(fetch(busy))return true;
        if(attempt==2 || !retryable_musicbrainz_status(busy.status))return false;
        unsigned delay=2u<<attempt;
        if(!busy.retry_after.empty()){
            unsigned seconds=0;
            for(wchar_t c:busy.retry_after){
                if(c<L'0' || c>L'9')return false;
                seconds=seconds*10+(c-L'0');
                if(seconds>10)return false;
            }
            if(seconds>delay)delay=seconds;
        }
        wait(delay*1000);
    }
}
