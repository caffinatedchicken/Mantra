#include <assert.h>
#include "../src/track_caption.h"
int main(void){
    assert(caption_length(L"sang.title.Mp3")==10);
    assert(caption_length(L"one.FLAC")==3);
    assert(caption_length(L"one.mp3.live")==12);
    assert(caption_length(L".mp3")==4);
    assert(!wcscmp(track_caption(L"nav://source/id\\0001 · Test.mp3"),L"01 · Test.mp3"));
    assert(!wcscmp(track_caption(L"nav://source/id\\0100 · Test.flac"),L"100 · Test.flac"));
    assert(!wcscmp(track_caption(L"nav://source/id\\09 · Test.flac"),L"09 · Test.flac"));
    assert(!wcscmp(track_caption(L"C:\\music\\0001 · Test.flac"),L"0001 · Test.flac"));
}
