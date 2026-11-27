#include "../src/m3u_lines.h"
#include <cassert>
#include <sstream>
#include <vector>
int main(){
    std::istringstream input("\xef\xbb\xbf#EXTM3U\r\n\r\n#EXTINF:20,x\nÆ.flac\r\nb.flac\nÆ.flac");
    std::vector<std::string> names;
    assert(read_m3u_lines(input,[&](auto &s){names.push_back(s);return true;}));
    assert((names==std::vector<std::string>{"Æ.flac","b.flac","Æ.flac"}));
    std::istringstream invalid(std::string("a\0b",3));
    assert(!read_m3u_lines(invalid,[](auto&){return true;}));
    std::istringstream unsupported("x.mp3\nvalid.flac");
    assert(!read_m3u_lines(unsupported,[](auto &s){return s=="valid.flac";}));
}
