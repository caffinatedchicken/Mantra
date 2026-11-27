/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MANTRA_PCM_H
#define MANTRA_PCM_H
#include <stdint.h>
#include <stddef.h>
/* dr_flac supplies signed samples left-aligned in 32 bits. Preserve their
   high bytes, including exact zero padding when the container is wider. */
static void pack_pcm(uint8_t *dst, const int32_t *src, size_t count, unsigned bytes) {
    for (size_t i = 0; i < count; ++i) {
        uint32_t value = (uint32_t)src[i] >> ((4 - bytes) * 8);
        for (unsigned j = 0; j < bytes; ++j) *dst++ = (uint8_t)(value >> (8*j));
    }
}
#endif
