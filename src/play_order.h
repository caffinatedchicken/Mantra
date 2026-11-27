/* SPDX-License-Identifier: GPL-3.0-or-later */
enum RepeatMode { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE };
static unsigned order_random(unsigned *state){
    unsigned x=*state;
    x^=x<<13;x^=x>>17;x^=x<<5;
    return *state=x;
}
/* Keep the chosen opening song, then draw every other row exactly once. */
static void make_order(int *rows,int count,int start,int shuffle,unsigned *seed){
    for(int i=0;i<count;i++)rows[i]=i;
    if(!shuffle || count<2)return;
    rows[start]=0;rows[0]=start;
    for(int i=count-1;i>1;i--){
        int other=1+(int)(order_random(seed)%(unsigned)i);
        int save=rows[i];rows[i]=rows[other];rows[other]=save;
    }
}
static int neighbour(int current,int count,int step,enum RepeatMode repeat,int automatic){
    if(count<=0 || current<0 || current>=count)return -1;
    if(automatic && repeat==REPEAT_ONE)return current;
    int target=current+step;
    if(target>=0 && target<count)return target;
    if(repeat==REPEAT_ALL)return step>0?0:count-1;
    return -1;
}
