/* SPDX-License-Identifier: GPL-3.0-or-later */
static int use_96_khz(unsigned source_rate, int saved_preference, int one_track) {
    return source_rate==192000 && (saved_preference || one_track);
}
