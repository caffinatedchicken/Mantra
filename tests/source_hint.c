#include <wchar.h>
#include <assert.h>
#include "../src/source_hint.h"
int main(void){
    assert(medium_words(L"Vinyl")==SOURCE_VINYL);
    assert(medium_words(L"D:\\artist\\album [Vinyl 24-96]")==SOURCE_VINYL);
    assert(medium_words(L"D:\\artist\\album [CD]")==SOURCE_CD);
    assert(medium_words(L"24-bit/96000")==SOURCE_UNKNOWN);
    assert(medium_words(L"16-bit 44100 Hz")==SOURCE_UNKNOWN);
    assert(medium_words(L"24-bit 44.1 digital master")==SOURCE_UNKNOWN);
    assert(medium_words(L"CD / vinyl")==SOURCE_UNKNOWN);
    assert(medium_words(L"vinyls")==SOURCE_UNKNOWN);
}
