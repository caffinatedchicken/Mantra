#include "../src/rabbit_library.h"
#include <cassert>
#include <cwctype>
int main(){
    std::map<std::wstring,std::vector<int>> catalog;
    auto normalize=[](std::wstring s){for(auto &c:s)c=std::towlower(c);return s;};
    index_rabbit_album(catalog,L"Alcest — Écailles de lune",0,normalize);
    index_rabbit_album(catalog,L"ALCEST — Écailles de lune",1,normalize);
    index_rabbit_album(catalog,L"Alcest — Album — second edition",2,normalize);
    index_rabbit_album(catalog,L"Other — Alcest",3,normalize);
    index_rabbit_album(catalog,L"No artist metadata",4,normalize);
    assert(catalog.size()==2);
    assert((catalog.at(L"alcest")==std::vector<int>{0,1,2}));
    assert(catalog.at(L"other").front()==3);
}
