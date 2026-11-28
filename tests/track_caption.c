#include <assert.h>
#include "../src/track_caption.h"
int main(void){
    assert(!wcscmp(track_caption(L"nav://source/id\\0001 · Test.mp3"),L"01 · Test.mp3"));
    assert(!wcscmp(track_caption(L"nav://source/id\\0100 · Test.flac"),L"100 · Test.flac"));
    assert(!wcscmp(track_caption(L"nav://source/id\\09 · Test.flac"),L"09 · Test.flac"));
    assert(!wcscmp(track_caption(L"C:\\music\\0001 · Test.flac"),L"0001 · Test.flac"));
}
