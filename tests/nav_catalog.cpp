#include "../src/nav_catalog.h"
#include <cassert>
#include <sstream>
int main(){
    NavCatalog c{"https://home/music","me",{{"id1","Same edition name"},{"id2","Same edition name"},{"id3","Æ \"test\" \\ and spaces"}}};
    std::stringstream data;assert(write_catalog(data,c));
    NavCatalog restored;assert(read_catalog(data,restored));
    assert(restored.albums.size()==3 && restored.albums[1].id=="id2" && restored.albums[2].title==c.albums[2].title);
    assert(!restored.ampache);
    c.ampache=true;c.albums[0].genre="Metal";
    std::stringstream amp;assert(write_catalog(amp,c) && read_catalog(amp,restored));
    assert(restored.ampache && restored.albums[0].genre=="Metal");
    std::istringstream legacy("MANTRA-NAV-1\n\"https://home\" \"me\" 1\n\"a\" \"album\"");
    NavCatalog old;assert(read_catalog(legacy,old) && !old.ampache && old.albums.size()==1);
    std::istringstream bad("MANTRA-NAV-1\n\"server\" \"user\" 2\n\"id\" \"title\"");
    assert(!read_catalog(bad,restored) && restored.albums.size()==3);
    std::stringstream empty;assert(write_catalog(empty,{}));assert(read_catalog(empty,restored) && restored.albums.empty());
}
