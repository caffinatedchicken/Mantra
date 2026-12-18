// SPDX-License-Identifier: GPL-3.0-or-later
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <wchar.h>
#include "visual_field.h"

int wmain(int argc,wchar_t **argv){
    if(argc!=3)return 1;
    HANDLE section=(HANDLE)(uintptr_t)wcstoull(argv[1],NULL,10);
    HANDLE request=(HANDLE)(uintptr_t)wcstoull(argv[2],NULL,10);
    VisualFrame *page=MapViewOfFile(section,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(VisualFrame));
    if(!page)return 2;
    CloseHandle(section);
    while(WaitForSingleObject(request,INFINITE)==WAIT_OBJECT_0){
        FieldInput input=page->input;
        if(input.scene>=FIELD_SCENES || !(input.aspect>0 && input.aspect<10000))return 3;
        for(int i=0;i<24;i++)if(!(input.bands[i]>=0 && input.bands[i]<=1))return 3;
        field_render(&input,page->pixels);
        InterlockedExchange((volatile LONG*)&page->ready,1);
    }
    return 4;
}
