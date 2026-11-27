/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MANTRA_FORMATS_H
#define MANTRA_FORMATS_H
typedef struct {
    unsigned width, valid;
    int plain;
} PcmLayout;

/* Within each container width, prefer a matching source precision. Some
   endpoints accept only their native valid-bit count, even for quieter low
   bits. Left-aligning the decoded integer represents every candidate exactly. */
static const PcmLayout pcm_layouts[] = {
    {16,16,0}, {16,16,1},
    {24,16,0}, {24,24,0}, {24,24,1},
    {32,16,0}, {32,24,0}, {32,32,0}, {32,32,1}
};
#define PCM_LAYOUT_COUNT (sizeof(pcm_layouts)/sizeof(pcm_layouts[0]))
#endif
