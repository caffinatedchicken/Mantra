/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../src/shield_source.h"
int wmain(int argc,wchar_t **argv){
    if(argc!=3)return 2;
    return shield_source(argv[1])!=SHIELD_NETWORK_DRIVE ||
           shield_source(argv[2])!=SHIELD_UNC ||
           shield_source(L"\\\\?\\UNC\\nas\\album")!=SHIELD_UNC ||
           shield_source(L"nav://server/song")!=SHIELD_SERVER ||
           shield_source(L"C:\\Music\\album")!=SHIELD_UNKNOWN_FILE;
}
