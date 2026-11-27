#include <assert.h>
#include <stddef.h>
#include "../src/formats.h"
/* Simulate a USB endpoint exposing one native layout at the requested rate. */
static int accepted(unsigned source, unsigned bits, unsigned valid, int plain) {
    for (size_t i=0;i<PCM_LAYOUT_COUNT;++i) {
        PcmLayout p=pcm_layouts[i];
        if (p.valid>=source && p.width==bits && p.valid==valid && p.plain==plain) return 1;
    }
    return 0;
}
int main(void) {
    for (int plain=0;plain<=1;++plain) {
        assert(accepted(16,24,24,plain));
        assert(accepted(24,24,24,plain));
        assert(!accepted(24,16,16,plain));
    }
    assert(accepted(16,32,24,0));
    assert(!accepted(32,32,24,0));
    for (size_t i=0;i<PCM_LAYOUT_COUNT;++i) {
        assert(pcm_layouts[i].valid<=pcm_layouts[i].width);
        assert(!pcm_layouts[i].plain || pcm_layouts[i].valid==pcm_layouts[i].width);
    }
    return 0;
}
