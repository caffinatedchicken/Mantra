#include "../src/listening_store.h"
#include <cassert>
#include <cstdio>
int main(int argc,char **argv){
    assert(argc==2);
    const std::string id="edition with ' quotes";
    ListeningStore::Snapshot rows;
    {
        ListeningStore db;assert(db.open(argv[1]));assert(!db.enabled());
        assert(db.play(id,"artist","track",42,false,100));assert(db.snapshot(rows) && rows.empty());
        assert(db.enable(true));assert(db.play(id,"artist","track",42,true,100));
        assert(db.mark(id,true,100) && db.mark(id,false,150));
    }
    ListeningStore db;assert(db.open(argv[1]) && db.enabled());assert(db.snapshot(rows));
    assert(rows.size()==1 && rows[id].seconds==42 && rows[id].completed==1 && rows[id].favourite && rows[id].last_draw==150);
    assert(db.enable(false) && db.play(id,"artist","track",99,false,200));
    assert(db.snapshot(rows) && rows[id].plays==1 && rows[id].last_play==100);
    assert(db.clear() && db.snapshot(rows) && rows.empty());
}
