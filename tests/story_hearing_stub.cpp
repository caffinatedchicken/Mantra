// SPDX-License-Identifier: GPL-3.0-or-later
// CI fixture: never packaged. Refuses to run without the zero-capability
// AppContainer token, reads the actual decoded WAV, and supplies synthetic text.
#define NOMINMAX
#include <windows.h>
#include "../src/story_hearing_core.h"
int main(int argc,char**argv){
    HANDLE token=nullptr;DWORD app=0,n=0;TOKEN_GROUPS caps{};
    bool isolated=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenIsAppContainer,&app,sizeof(app),&n)&&app&&
        GetTokenInformation(token,TokenCapabilities,&caps,sizeof(caps),&n)&&!caps.GroupCount;
    if(token)CloseHandle(token);
    if(!isolated||argc!=4)return 5;
    for(auto p:{"model.bin","vad.bin"}){std::ifstream f(p,std::ios::binary);if(f.get()!='M')return 2;}
    if(!strcmp(argv[1],"validate"))return 0;
    std::vector<float> audio;if(!hearing::wav("speech.wav",audio)||audio.size()<16000)return 5;
    std::vector<hearing::Speech> s;
    unsigned duration=(unsigned)(audio.size()/16);
    for(unsigned start:{1u,180001u})for(unsigned t=start;t<start+80000&&t+5000<=duration;t+=20000)
        s.push_back({t,t+5000,start==1?"market, street, town square, village, vendors, cobblestones":"forest, trees, leaves, birds, undergrowth, canopy"});
    std::ofstream out("result.tsv",std::ios::binary),counts("result.count");out<<hearing::encode(s);counts<<0;return out&&counts?0:5;
}
