// SPDX-License-Identifier: GPL-3.0-or-later
/* Keep a gap between the readout and seek bar at the bottom. */
static int readout_height(int detached,int detailed,int requested,int height){
    int room=height>226?height-226:0;
    if(!detached || requested<=room)return requested;
    return detailed?0:room;
}
