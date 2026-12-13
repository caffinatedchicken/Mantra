#include <assert.h>
#include "../src/now_fields.h"
int main(void){
    assert(copyable_label(L"Björk — Jóga"));
    assert(copyable_label(L"Live: Copenhagen"));
    assert(!copyable_label(L"https://user:pw@example.invalid/song"));
    assert(!copyable_label(L"nav://internal\\track"));
    assert(!copyable_label(L"stream?token=example"));
    assert(!copyable_label(L"Bearer example"));
    assert(!copyable_label(L"album\r\nAuthorization"));
}
