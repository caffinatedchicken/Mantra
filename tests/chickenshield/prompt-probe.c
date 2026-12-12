/* Exercise the native dialog flags using a synthetic account, without network I/O. */
#define UNICODE
#include <winsock2.h>
#include "../../src/sharesmb/auth_windows.h"
int wmain(void){
    ShareLogin *s=share_login_alloc();
    if(!s)return 2;
    StringCchCopyW(s->root,ARRAYSIZE(s->root),L"\\\\TESTNAS\\Fixture");
    StringCchCopyW(s->target,ARRAYSIZE(s->target),L"MANTRA/ChickenShieldTestDialog");
    StringCchCopyW(s->expected,ARRAYSIZE(s->expected),L"TESTNAS\\Fixture");
    DWORD rc=share_get_login(s,NULL,TRUE,TRUE);
    share_login_free(s);
    return rc==ERROR_CANCELLED?1:2;
}
