/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <wchar.h>
static const wchar_t shield_key[]=L"unused";
#include "../../src/shield_probe.h"

int wmain(int argc,wchar_t **argv){
    if(argc!=5)return 2;
    WSADATA wsa;NET_LUID luid;GUID guid;
    if(WSAStartup(MAKEWORD(2,2),&wsa) || ConvertInterfaceIndexToLuid(_wtoi(argv[1]),&luid) || ConvertInterfaceLuidToGuid(&luid,&guid))return 2;
    wchar_t result[64]=L"";
    BOOL ok=observe_endpoint(&guid,wcschr(argv[2],L':')?AF_INET6:AF_INET,argv[2],(USHORT)_wtoi(argv[3]),result,64);
    WSACleanup();
    if(ok && !wcscmp(result,argv[4]))return 0;
    fwprintf(stderr,L"Expected %ls, received '%ls'\n",argv[4],result);return 1;
}
