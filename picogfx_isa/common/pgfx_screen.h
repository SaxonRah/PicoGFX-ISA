/* SPDX-License-Identifier: GPL-2.0-or-later
 * The 256-color screen of the daughter: 320 pixels wide, up to 240 rows, one
 * byte per pixel and a palette. It uses the memory of the RGB565 surface, so
 * only one of the two exists at a time. A packed block (GFX_PACKED) fills it. */
#ifndef PGFX_SCREEN_H
#define PGFX_SCREEN_H
#include "pgfx_protocol.h"
typedef struct gfx_screen {
    uint8_t on,stretch;
    uint16_t rows;            /* of the picture; it is centered or stretched to 240 */
    uint8_t row[PGFX_H+1];    /* first output row of each picture row */
    uint16_t pal[256];        /* RGB565 */
    uint32_t lut[256];        /* the same as output words */
    uint8_t coded;            /* the tables below are there */
    /* What the next bits of a frame mean: from the top the length of the code (0:
     * none), what to do, how many more bits belong to it, and the least number. */
    uint32_t symbol[1u<<GFX_CODE_BITS],back[2][1u<<GFX_CODE_BACK_BITS];
} gfx_screen;
/* Run the operations in one frame's n bytes (see docs/PROTOCOL.md). out: the
 * output words, 320x240. Repeating a frame gives the same picture. */
uint8_t gfx_screen_run(gfx_screen *v,gfx_surface *s,uint32_t *out,const uint32_t *data,unsigned n);
/* Back to RGB565, with the picture as it is. Nothing if it is not on. */
void gfx_screen_leave(gfx_screen *v,gfx_surface *s);
#endif
