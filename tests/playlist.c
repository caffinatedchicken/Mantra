/* Test playlist ordering, duplicate paths and a registry save/load round trip. */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#include <assert.h>
typedef intptr_t LRESULT, LPARAM;
typedef unsigned DWORD;
typedef int LONG;
#define MAXDWORD UINT32_MAX
#define _wcsdup wcsdup
enum { LB_ERR=-1,LB_ADDSTRING,LB_GETITEMDATA,LB_SETITEMDATA,LB_SETCURSEL,LB_GETCOUNT,LB_RESETCONTENT,LB_DELETESTRING,
       HKEY_CURRENT_USER,REG_MULTI_SZ,RRF_RT_REG_MULTI_SZ,ERROR_SUCCESS=0 };
static int playlist,count;
static LPARAM rows[8];
static unsigned char *saved;
static DWORD saved_size;
static void status(const wchar_t *msg){assert(0);}
static LRESULT SendMessageW(int h,int msg,int row,LPARAM value){
    switch(msg){
    case LB_GETITEMDATA:return row>=0 && row<count?rows[row]:LB_ERR;
    case LB_ADDSTRING:assert(count<8);return count++;
    case LB_SETITEMDATA:rows[row]=value;return 0;
    case LB_DELETESTRING:
        if(row<0 || row>=count)return LB_ERR;
        memmove(rows+row,rows+row+1,(count-row-1)*sizeof(*rows));
        return --count;
    case LB_GETCOUNT:return count;
    case LB_RESETCONTENT:count=0;return 0;
    default:return 0;
    }
}
static int RegSetKeyValueW(int h,const wchar_t *key,const wchar_t *name,int type,void *data,DWORD len){
    free(saved);saved=malloc(len);memcpy(saved,data,len);saved_size=len;return 0;
}
static int RegGetValueW(int h,const wchar_t *key,const wchar_t *name,int type,void *unused,void *data,DWORD *len){
    if(data){assert(*len>=saved_size);memcpy(data,saved,saved_size);}
    *len=saved_size;return 0;
}
#include "../src/playlist.h"
int main(void){
    const wchar_t *paths[]={L"D:\\B\\intro.flac",L"D:\\A\\intro.flac",L"D:\\B\\intro.flac"};
    for(int i=0;i<3;i++)assert(append_path(paths[i]));
    save_playlist();free_playlist();restore_playlist();assert(count==3);
    for(int i=0;i<count;i++)assert(!wcscmp(queue_path(i),paths[i]));
    unsigned last=queue_entry(2)->id;
    assert(delete_queue_entry(0)==2);
    assert(!wcscmp(queue_path(0),paths[1]) && queue_entry(1)->id==last);
    assert(delete_queue_entry(2)==LB_ERR);
    save_playlist();free_playlist();restore_playlist();
    assert(count==2 && !wcscmp(queue_path(0),paths[1]) && !wcscmp(queue_path(1),paths[2]));
    free_playlist();save_playlist();restore_playlist();assert(!count);
    free(saved);
}
