#include <assert.h>
#include "../src/output_policy.h"
int main(void){
    assert(use_96_khz(192000,1,0));
    assert(use_96_khz(192000,0,1));
    assert(!use_96_khz(192000,0,0));
    assert(!use_96_khz(96000,1,0));
    assert(!use_96_khz(44100,1,0));
}
