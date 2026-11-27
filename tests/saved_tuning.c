#include <assert.h>
#include <stddef.h>
#include <wchar.h>
typedef unsigned DWORD;
enum {HKEY_CURRENT_USER, RRF_RT_REG_DWORD, REG_DWORD, ERROR_SUCCESS=0};
static const wchar_t *queue_key=L"test";
static DWORD stored;
static int present;
static int RegGetValueW(int root,const wchar_t *key,const wchar_t *name,int type,void *unused,DWORD *out,DWORD *size){
    assert(key==queue_key && !wcscmp(name,L"TuningHz") && type==RRF_RT_REG_DWORD && *size==sizeof(stored));
    if(!present)return 1;
    *out=stored;return 0;
}
static int RegSetKeyValueW(int root,const wchar_t *key,const wchar_t *name,int type,const DWORD *value,DWORD size){
    assert(key==queue_key && !wcscmp(name,L"TuningHz") && type==REG_DWORD && size==sizeof(stored));
    present=1;stored=*value;return 0;
}
#include "../src/saved_tuning.h"
int main(void){
    assert(read_tuning_preference()==440);
    assert(save_tuning_preference(432) && read_tuning_preference()==432);
    assert(save_tuning_preference(440) && read_tuning_preference()==440);
    stored=528;assert(read_tuning_preference()==440);
}
