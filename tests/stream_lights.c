#include <assert.h>
#include "../src/stream_lights.h"
int main(void){
    assert(stream_lamps(LINK_HTTPS).second==LAMP_GREEN);
    assert(stream_lamps(LINK_UNKNOWN_TLS).second==LAMP_DIM);
    assert(stream_lamps(LINK_TLS_ERROR).second==LAMP_RED);
    assert(stream_lamps(LINK_HTTP_BLOCKED).second==LAMP_RED);
    assert(stream_lamps(LINK_PROXY_FAILED).first==LAMP_RED);
    assert(stream_lamps(LINK_FAILED).first==LAMP_RED);
    assert(stream_lamps(LINK_CACHE).first==LAMP_DIM);
    assert(stream_lamps(LINK_DONE).second==LAMP_DIM);
    assert(!*stream_lamps(LINK_IDLE).link);
    assert(stream_lamps(LINK_OPENING).first==LAMP_AMBER);
}
