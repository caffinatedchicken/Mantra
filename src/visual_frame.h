// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// No pointers, strings, stream IDs or variable-length data cross the boundary.
enum { FIELD_W=800, FIELD_H=500, FIELD_SIZE=FIELD_W*FIELD_H, FIELD_SCENES=3 };
typedef struct {
    uint32_t scene;
    float aspect, bands[24];
} FieldInput;
typedef struct {
    volatile int32_t ready;
    FieldInput input;
    uint32_t pixels[FIELD_SIZE];
} VisualFrame;
