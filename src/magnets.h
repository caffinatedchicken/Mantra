/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Positive overlap avoids joining unrelated corners. Distances are in pixels. */
static int snap_edge(RECT moving, RECT target,int tolerance,int *dx,int *dy){
    int best=tolerance+1;
    *dx=*dy=0;
    if(moving.top<target.bottom && moving.bottom>target.top){
        int shift=target.left-moving.right;
        if(abs(shift)<best){best=abs(shift);*dx=shift;}
        shift=target.right-moving.left;
        if(abs(shift)<best){best=abs(shift);*dx=shift;}
    }
    if(moving.left<target.right && moving.right>target.left){
        int shift=target.top-moving.bottom;
        if(abs(shift)<best){best=abs(shift);*dx=0;*dy=shift;}
        shift=target.bottom-moving.top;
        if(abs(shift)<best){best=abs(shift);*dx=0;*dy=shift;}
    }
    return best;
}
