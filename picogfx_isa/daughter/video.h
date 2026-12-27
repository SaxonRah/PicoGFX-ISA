/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef GFX_VIDEO_H
#define GFX_VIDEO_H
#include <stdbool.h>
#include "pgfx_protocol.h"
extern uint32_t gfx_video_words[PGFX_W*PGFX_H]; /* what the monitor shows (scanline.h) */
bool gfx_video_start(const gfx_surface *s); /* Starts autonomous DMA and returns */
void gfx_video_refresh(const gfx_surface *s,unsigned y0,unsigned y1); /* rows y0..y1-1 */
#endif
