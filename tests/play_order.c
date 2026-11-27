#include <assert.h>
#include "../src/play_order.h"
int main(void){
    int rows[19];
    unsigned seed=77;
    for(int n=1;n<=19;n++)for(int start=0;start<n;start++){
        make_order(rows,n,start,0,&seed);
        for(int i=0;i<n;i++)assert(rows[i]==i);
        make_order(rows,n,start,1,&seed);
        assert(rows[0]==start);
        unsigned seen=0;
        for(int i=0;i<n;i++){
            assert(rows[i]>=0 && rows[i]<n && !(seen&(1u<<rows[i])));
            seen|=1u<<rows[i];
        }
    }
    assert(neighbour(0,4,-1,REPEAT_OFF,0)==-1);
    assert(neighbour(3,4,1,REPEAT_OFF,1)==-1);
    assert(neighbour(3,4,1,REPEAT_ALL,1)==0);
    assert(neighbour(0,4,-1,REPEAT_ALL,0)==3);
    assert(neighbour(2,4,1,REPEAT_ONE,1)==2);
    assert(neighbour(2,4,1,REPEAT_ONE,0)==3);
    assert(neighbour(2,4,-1,REPEAT_ONE,0)==1);
    assert(neighbour(0,1,1,REPEAT_ALL,1)==0);
    assert(neighbour(0,0,1,REPEAT_ALL,1)==-1);
}
