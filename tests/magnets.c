#include <assert.h>
#include <stdlib.h>
typedef struct {int left,top,right,bottom;} RECT;
#include "../src/magnets.h"
int main(void){
    int x,y;RECT main={-100,100,700,500};
    assert(snap_edge((RECT){0,509,400,800},main,12,&x,&y)==9 && x==0 && y==-9);
    assert(snap_edge((RECT){710,200,990,410},main,12,&x,&y)==10 && x==-10 && y==0);
    assert(snap_edge((RECT){0,520,400,800},main,12,&x,&y)>12);
    assert(snap_edge((RECT){800,502,1200,800},main,12,&x,&y)>12);
    assert(snap_edge((RECT){-500,160,-107,400},main,12,&x,&y)==7 && x==7);
    assert(snap_edge((RECT){10,-200,450,96},main,12,&x,&y)==4 && y==4);
}
