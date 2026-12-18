// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
/* Observations for the current audio request only. */
enum StreamLightState { LINK_IDLE, LINK_OPENING, LINK_HTTPS, LINK_CACHE,
    LINK_FAILED, LINK_TLS_ERROR, LINK_HTTP_BLOCKED, LINK_UNKNOWN_TLS, LINK_DONE, LINK_PROXY_FAILED };
enum LampColor { LAMP_DIM, LAMP_GREEN, LAMP_RED, LAMP_AMBER };
typedef struct {const wchar_t *link,*tls;enum LampColor first,second;} Lamps;
static inline Lamps stream_lamps(int state){
    static const Lamps states[]={
        {L"",L"",LAMP_DIM,LAMP_DIM},{L"Wait",L"TLS ?",LAMP_AMBER,LAMP_DIM},
        {L"Link",L"TLS",LAMP_GREEN,LAMP_GREEN},{L"Cache",L"TLS –",LAMP_DIM,LAMP_DIM},
        {L"Failed",L"TLS ?",LAMP_RED,LAMP_DIM},{L"Failed",L"TLS !",LAMP_RED,LAMP_RED},
        {L"Blocked",L"HTTP",LAMP_RED,LAMP_RED},{L"Link",L"TLS ?",LAMP_GREEN,LAMP_DIM},
        {L"Read",L"TLS –",LAMP_DIM,LAMP_DIM},{L"Proxy",L"TLS ?",LAMP_RED,LAMP_DIM}
    };
    return states[state>=LINK_IDLE && state<=LINK_PROXY_FAILED?state:LINK_IDLE];
}
