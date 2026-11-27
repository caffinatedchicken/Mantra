/* SPDX-License-Identifier: GPL-3.0-or-later */
enum TrackAction { TRACK_IGNORE, TRACK_SELECT, TRACK_PLAY };
static enum TrackAction track_action(unsigned notification) {
    switch (notification) {
    case LBN_SELCHANGE: return TRACK_SELECT;
    case LBN_DBLCLK: return TRACK_PLAY;
    default: return TRACK_IGNORE;
    }
}
