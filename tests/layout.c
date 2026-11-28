#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
typedef unsigned DWORD;
typedef int HWND;
typedef struct {int x,y;} POINT;
typedef struct {int left,top,right,bottom;} RECT;
typedef struct {unsigned length,showCmd;RECT rcNormalPosition;} WINDOWPLACEMENT;
enum {FREE_PANEL=-1,PANEL_COUNT=2,MAIN_PANEL=2,HKEY_CURRENT_USER,REG_BINARY,RRF_RT_REG_BINARY,
    ERROR_SUCCESS=0,MONITOR_DEFAULTTONULL=0,SW_SHOWMAXIMIZED=3,SW_SHOWNORMAL=1};
static int split1=320,split2=660,attached_to[2]={2,0},floats[2]={1,2};
static POINT relative_pos[2]={{0,400},{350,0}};
static const wchar_t *queue_key=L"test";
static RECT rects[4]={{0},{10,420,360,720},{360,420,630,720},{10,20,900,420}};
static unsigned char saved[512];static DWORD saved_size;
static HWND panel_window(int i){return i==MAIN_PANEL?3:floats[i];}
static void GetWindowRect(HWND h,RECT *r){*r=rects[h];}
static void GetWindowPlacement(HWND h,WINDOWPLACEMENT *p){p->rcNormalPosition=rects[h];p->showCmd=1;}
static void SetWindowPlacement(HWND h,WINDOWPLACEMENT *p){rects[h]=p->rcNormalPosition;}
static int MonitorFromRect(const RECT *r,int flag){return r->left<2000;}
static int IsRectEmpty(const RECT *r){return r->left>=r->right || r->top>=r->bottom;}
static void toggle_float(int i){floats[i]=i+1;}
static void layout_panels(void){}
static void RegSetKeyValueW(int h,const wchar_t *k,const wchar_t *n,int type,const void *p,DWORD size){
    assert(size<=sizeof(saved));memcpy(saved,p,size);saved_size=size;
}
static int RegGetValueW(int h,const wchar_t *k,const wchar_t *n,int type,void *unused,void *p,DWORD *size){
    if(*size<saved_size)return 1;memcpy(p,saved,saved_size);*size=saved_size;return 0;
}
static unsigned arranged;
static void arrange_listening_windows(void){++arranged;}
#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#include "../src/start_layout.h"
#include "../src/saved_layout.h"
int main(void){
    RECT main,panels[2];
    assert(starter_rects((RECT){-1920,40,0,1080},876,482,&main,panels));
    assert(main.left>=-1920 && panels[0].left==main.right && panels[1].top==panels[0].bottom && panels[1].bottom<=1080);
    assert(starter_rects((RECT){0,0,1280,720},876,482,&main,panels));
    assert(panels[0].top==main.bottom && panels[1].left==panels[0].right && panels[1].bottom<=720);
    assert(!starter_rects((RECT){0,0,800,600},876,482,&main,panels));
    restore_layout();assert(arranged==1);
    save_layout();memset(floats,0,sizeof(floats));memset(rects,0,sizeof(rects));
    attached_to[0]=attached_to[1]=FREE_PANEL;split1=100;split2=200;
    restore_layout();assert(floats[0] && floats[1]);assert(arranged==1);assert(split1==320 && split2==660);
    assert(rects[1].top==420 && rects[2].left==360 && rects[3].top==20);
    assert(attached_to[0]==MAIN_PANEL && attached_to[1]==0);
}
