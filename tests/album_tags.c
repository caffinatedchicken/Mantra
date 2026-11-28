#define DR_FLAC_IMPLEMENTATION
#include "../src/album_tags.h"
#include <assert.h>
int main(int argc,char **argv){
    AlbumTags tags={0};
    assert(argc==2 || argc==4);
    drflac *f=drflac_open_file_with_metadata(argv[1],album_tags,&tags,NULL);
    assert(f && f->sampleRate==96000 && !strcmp(tags.album,"Edition B") && !strcmp(tags.artist,"Various"));
    if(argc==4)assert(!strcmp(tags.track_artist,argv[2]) && !strcmp(tags.title,argv[3]));
    drflac_close(f);
}
