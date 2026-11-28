#include <assert.h>
#include "../src/skin_format.h"
int main(void){
    SavedFace s={0};
    for(unsigned i=0;i<4;i++){
        char data[80];snprintf(data,sizeof(data),"MANTRA-SKIN-2 %u 0 230 360\n",i);
        assert(read_face(data,&s) && s.face==i && s.colors.display==230);
    }
    assert(read_face("MANTRA-SKIN-1 100 20 1",&s) && s.face==3);
    assert(!read_face("MANTRA-SKIN-2 4 10 20 30",&s));
    assert(!read_face("MANTRA-SKIN-2 0 0 361 10",&s));
    assert(!read_face("MANTRA-SKIN-2 0 10 20 30 junk",&s));
}
