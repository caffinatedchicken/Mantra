#include "../src/roulette.h"
#include <cassert>
#include <cwchar>
#include <cstring>
#include <filesystem>
#include <set>
namespace fs=std::filesystem;
static int running(){return 0;}
static int cancel(){return 1;}
int main(int argc,char **argv){
    assert(argc==2);
    const auto root=fs::path(argv[1]);
    Roulette *r=roulette_create();unsigned seed=27;
    assert(roulette_draw(r,-1,-1,&seed)==-1);
    assert(roulette_root(r,root.wstring().c_str()));
    assert(roulette_root(r,(root/"Vinyl").wstring().c_str()));
    assert(roulette_scan(r,cancel)==0 && roulette_scan(r,running)==1);
    int metal=-1;
    for(int i=0;i<roulette_genres(r);i++)if(!strcmp(roulette_genre(r,i),"Metal"))metal=i;
    assert(metal>=0);
    std::set<int> ids;std::set<std::wstring> paths;
    int previous=-1;
    for(int i=0;i<100;i++){
        int id=roulette_draw(r,-1,previous,&seed);assert(id>=0 && id!=previous);
        ids.insert(id);paths.insert(roulette_path(r,id));previous=id;
    }
    assert(ids.size()==3 && paths.size()==3);
    previous=-1;paths.clear();
    for(int i=0;i<10;i++){
        int id=roulette_draw(r,metal,previous,&seed);
        assert(id>=0 && id!=previous && strstr(roulette_title(r,id),"Same Album"));
        paths.insert(roulette_path(r,id));previous=id;
    }
    assert(paths.size()==2);
    roulette_free(r);
}
