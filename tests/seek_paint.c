#include <assert.h>
#include <string.h>
typedef int HWND,HDC,HBRUSH,LPARAM_dummy;
typedef long LPARAM;
typedef struct {int left,top,right,bottom;} RECT;
#define TBM_GETCHANNELRECT 1
#define TBM_GETPOS 2
#define DC_BRUSH 1
#define RGB(r,g,b) (r)
static int dark=0, pos, color,width=214;
static unsigned char screen[48][720],reference[48][720];
static void GetClientRect(HWND bar,RECT *r){*r=(RECT){0,0,width,39};}
static long SendMessageW(HWND bar,int msg,int wp,LPARAM lp){
    if(msg==TBM_GETCHANNELRECT)*(RECT*)lp=(RECT){7,0,width-7,0};
    return msg==TBM_GETPOS?pos:0;
}
static int MulDiv(int a,int b,int c){return (a*b+c/2)/c;}
static int cache_percent(void){return 72;}
#define skin_color(a,b,c,d) (d)
static int GetStockObject(int brush){return brush;}
static void SetDCBrushColor(int dc,int v){color=v;}
static void FillRect(int dc,RECT *r,int brush){
    for(int y=r->top;y<r->bottom;y++)for(int x=r->left;x<r->right;x++)
        screen[y][x]=brush?color:0;
}
static int IsWindowEnabled(HWND bar){return 1;}
static int GetFocus(void){return 0;}
static void DrawFocusRect(int dc,RECT *r){}
#include "../src/seek_paint.h"
int main(void){
    for(width=214;width<710;width+=123){
        for(pos=0;pos<=10000;pos+=50)paint_timeline(1,1);
        pos=2777;paint_timeline(1,1);
        memcpy(reference,screen,sizeof(screen));
        memset(screen,0,sizeof(screen));
        paint_timeline(1,1);
        for(int y=0;y<39;y++)assert(!memcmp(reference[y],screen[y],width));
        int thumb=0;
        for(int x=0;x<width;x++)thumb+=screen[12][x]==247;
        assert(thumb==7);
    }
}
