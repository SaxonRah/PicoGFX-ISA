/* SPDX-License-Identifier: GPL-2.0-or-later
 * Two pictures for the monitor: one goes out, the next one is written into the other. */
#ifndef GFX_VIDEO_H
#define GFX_VIDEO_H
#include <stdbool.h>
#include "pgfx_protocol.h"
bool gfx_video_start(const gfx_surface *s); /* Starts autonomous DMA and returns */
void gfx_video_refresh(const gfx_surface *s,unsigned y0,unsigned y1); /* rows y0..y1-1, in gfx_video_newest */
gfx_out *gfx_video_newest(void);  /* what the monitor shows, or will from its next round on */
gfx_out *gfx_video_back(void);    /* the other one, as soon as the monitor is done with it: up to a round */
uint32_t gfx_video_flip(void);    /* that one is the newest now. When it can be seen, by time_us_32 */
#endif
