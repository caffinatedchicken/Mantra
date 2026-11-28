#include <assert.h>
#include "../src/compact_display.h"
int main(void){
    assert(readout_height(1,1,99,325)==99);
    assert(readout_height(1,1,99,324)==0);
    assert(readout_height(1,1,0,423)==0);
    assert(readout_height(1,0,25,251)==25);
    assert(readout_height(0,1,99,575)==99);
}
