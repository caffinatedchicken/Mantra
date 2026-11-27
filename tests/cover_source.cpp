#include "../src/roulette.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc,char **argv){
    assert(argc==3);
    Roulette *r=roulette_create();unsigned seed=17;
    assert(roulette_root(r,std::filesystem::path(argv[1]).wstring().c_str()));
    assert(roulette_scan(r,nullptr)==1);
    int id=roulette_draw(r,-1,-1,&seed);assert(id>=0);
    uint64_t offset;unsigned size;
    auto sample=std::filesystem::path(roulette_art(r,id,&offset,&size));
    std::ifstream src(sample,std::ios::binary),art(argv[2],std::ios::binary);
    std::vector<char> want{std::istreambuf_iterator<char>(art),{}},got(size);
    assert(offset && size==want.size());
    src.seekg(offset);src.read(got.data(),size);
    assert(src && got==want);
    roulette_free(r);
}
