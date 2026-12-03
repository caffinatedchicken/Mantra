/* SPDX-License-Identifier: GPL-3.0-or-later
   Isolated Windows integration fixture. Filters apply only to the fixture executable.
   Two persistent rules are replaced together, including across guard process restarts. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <initguid.h>
#include <fwpmu.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <wchar.h>

static const GUID rules[]={
    {0x978c5372,0xec6d,0x4513,{0x8c,0xed,0x0d,0xa7,0x57,0x05,0x63,0x20}},
    {0xa349f37e,0x2573,0x4049,{0x81,0xa1,0x95,0x32,0xfb,0xcc,0x87,0x81}}
};
static DWORD install(HANDLE engine,int family,FWP_BYTE_BLOB *app,NET_LUID *adapter){
    FWPM_FILTER_CONDITION0 conditions[2]={0};
    conditions[0].fieldKey=FWPM_CONDITION_ALE_APP_ID;
    conditions[0].matchType=FWP_MATCH_EQUAL;
    conditions[0].conditionValue.type=FWP_BYTE_BLOB_TYPE;
    conditions[0].conditionValue.byteBlob=app;
    conditions[1].fieldKey=FWPM_CONDITION_IP_LOCAL_INTERFACE;
    conditions[1].matchType=FWP_MATCH_NOT_EQUAL;
    conditions[1].conditionValue.type=FWP_UINT64;
    conditions[1].conditionValue.uint64=&adapter->Value;
    FWPM_FILTER0 filter={0};
    filter.filterKey=rules[family];
    filter.displayData.name=L"MANTRA ChickenShield direct socket test";
    filter.flags=FWPM_FILTER_FLAG_PERSISTENT;
    filter.layerKey=family?FWPM_LAYER_ALE_AUTH_CONNECT_V6:FWPM_LAYER_ALE_AUTH_CONNECT_V4;
    filter.subLayerKey=FWPM_SUBLAYER_UNIVERSAL;
    filter.weight.type=FWP_EMPTY;
    filter.action.type=FWP_ACTION_BLOCK;
    filter.numFilterConditions=2;
    filter.filterCondition=conditions;
    return FwpmFilterAdd0(engine,&filter,NULL,NULL);
}
int wmain(int argc,wchar_t **argv){
    BOOL remove=argc==2 && !wcscmp(argv[1],L"remove");
    if(!remove && argc!=3)return 2;
    NET_LUID luid={0};
    FWP_BYTE_BLOB *app=NULL;
    HANDLE engine=NULL;
    DWORD error=ERROR_SUCCESS;
    if(!remove){
        wchar_t *end=NULL;
        unsigned long index=wcstoul(argv[2],&end,10);
        if(!end || *end || !index)return 2;
        error=ConvertInterfaceIndexToLuid(index,&luid);
        if(error==ERROR_SUCCESS)error=FwpmGetAppIdFromFileName0(argv[1],&app);
    }
    if(!error)error=FwpmEngineOpen0(NULL,RPC_C_AUTHN_WINNT,NULL,NULL,&engine);
    if(!error)error=FwpmTransactionBegin0(engine,0);
    if(!error){
        for(int i=0;i<2 && !error;i++){
            error=FwpmFilterDeleteByKey0(engine,&rules[i]);
            if(error==FWP_E_FILTER_NOT_FOUND)error=ERROR_SUCCESS;
            if(!error && !remove)error=install(engine,i,app,&luid);
        }
        if(error)FwpmTransactionAbort0(engine);
        else error=FwpmTransactionCommit0(engine);
    }
    if(app)FwpmFreeMemory0((void**)&app);
    if(engine)FwpmEngineClose0(engine);
    if(error)fwprintf(stderr,L"WFP policy error 0x%08lx\n",error);
    return error?1:0;
}
