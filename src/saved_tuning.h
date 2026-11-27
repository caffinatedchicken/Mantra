/* SPDX-License-Identifier: GPL-3.0-or-later */
static DWORD read_tuning_preference(void){
    DWORD value=0,size=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,queue_key,L"TuningHz",RRF_RT_REG_DWORD,NULL,&value,&size)==ERROR_SUCCESS && value==432)return 432;
    return 440;
}
static int save_tuning_preference(DWORD hz){
    return RegSetKeyValueW(HKEY_CURRENT_USER,queue_key,L"TuningHz",REG_DWORD,&hz,sizeof(hz))==ERROR_SUCCESS;
}
