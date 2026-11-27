/* Regression: list focus changes can occur between pressing and releasing
   the mouse over the retry button. Only a real track selection may hide it. */
#include <assert.h>
enum { LBN_SELCHANGE=1, LBN_DBLCLK=2, LBN_SELCANCEL=3, LBN_SETFOCUS=4, LBN_KILLFOCUS=5 };
#include "../src/track_action.h"
int main(void) {
    assert(track_action(LBN_SELCHANGE)==TRACK_SELECT);
    assert(track_action(LBN_DBLCLK)==TRACK_PLAY);
    assert(track_action(LBN_SETFOCUS)==TRACK_IGNORE);
    assert(track_action(LBN_KILLFOCUS)==TRACK_IGNORE);
    assert(track_action(LBN_SELCANCEL)==TRACK_IGNORE);
}
