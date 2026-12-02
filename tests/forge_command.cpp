#include "../src/forge_format.h"
#include <iostream>
int main(int argc,char **argv){
    if(argc!=9)return 1;
    auto wide=[](const char *v){return std::filesystem::u8path(v).wstring();};
    forge::Settings s;s.format=static_cast<forge::Format>(std::stoi(argv[1]));s.kbps=std::stoi(argv[2]);s.rate=std::stoi(argv[3]);s.bits=std::stoi(argv[4]);
    MixTrack t;t.title=L"Song \"A\"";t.artist=L"Test Artist";t.mp3=std::filesystem::path(argv[5]).extension()==".mp3";
    for(auto &v:forge::command("ffmpeg",argv[5],argv[6],argv[7],s,wide(argv[8]),t,2,12))
        std::cout<<std::filesystem::path(v).u8string()<<'\0';
}
