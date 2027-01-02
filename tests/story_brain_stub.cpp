// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include "../src/story_brain_core.h"
int main(int argc,char**argv){
    HANDLE token=nullptr;DWORD app=0,n=0;TOKEN_GROUPS caps{};
    bool isolated=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenIsAppContainer,&app,sizeof(app),&n)&&app&&
        GetTokenInformation(token,TokenCapabilities,&caps,sizeof(caps),&n)&&!caps.GroupCount;
    if(token)CloseHandle(token);
    if(!isolated||argc!=4||strcmp(argv[1],"scan")||!brain::model_header("brain.gguf"))return 5;
    unsigned count=(unsigned)atoi(argv[3]);
    for(unsigned i=0;i<count;i++){
        std::ifstream q("question"+std::to_string(i)+".txt");if(q.peek()==EOF)return 5;
        std::ofstream out("verdict"+std::to_string(i)+".txt.tmp",std::ios::binary);out<<"MENTIONED";out.close();if(!out)return 5;
        if(std::rename(("verdict"+std::to_string(i)+".txt.tmp").c_str(),("verdict"+std::to_string(i)+".txt").c_str()))return 5;
    }
    return 0;
}
